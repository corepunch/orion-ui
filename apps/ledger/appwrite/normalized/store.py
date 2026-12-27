"""Fresh typed cloud storage contract. Server-only, unprovisioned.

Appwrite normalized current rows are authoritative; an immutable revision
receipt and all row changes publish in one bounded transaction. No v2/v3
migration, no snapshot-wide save, no local financial replica.
"""
from __future__ import annotations

import hashlib
import datetime
import time
import json
from copy import deepcopy
from collections import Counter
import re
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"identity"))
from registry import Conflict,DEMO_BOOK_HASH,is_demo_name,profile_for_name,REVIEWED_DEMO_PROFILES
from storage_policy import require_storage,require_organization,FRANKFURT
from schema import schema_for,validate_row,current_cloud_root,load_schema,native_double

MAX_DATA_OPS=99
MAX_SEED_BATCH=50
DEMO_MAX_ROWS=512
DEMO_MAX_REVISIONS=32
DEMO_MAX_DATA_OPS=32
DEMO_MIN_SAVE_SECONDS=1
PROTECTED={"posting_revisions","revision_entries","revision_lines","revision_bank_allocations",
           "stock_operations","period_closures","reversal_links","issued_originals","issued_original_chunks",
           "supplier_originals","supplier_original_chunks"}
MASTER={"organizations","counterparties","items"}
PERIOD_TABLES={"period_locks","period_closures"}
SUPPORTED=MASTER|PERIOD_TABLES|{"bank_accounts","documents","doc_lines","entries","posting_revisions","revision_entries","revision_lines"}
GATED={"reversal_links","bank_allocations","revision_bank_allocations",
       "issued_originals","issued_original_chunks","supplier_originals","supplier_original_chunks"}
CHILDREN={"doc_lines","entries","asset_lines","payroll_lines"}
IDENTITY="id"
# Only exact, ordinary domestic draft types; no RU legacy, bank, goods receipt,
# stock, asset, manual journal or local compensation/credit-document type.
# Only specific ordinary service kinds are admitted. Reverse references
# use generated fresh-schema indexes and never scan unrelated records.
DRAFT_SERVICE_KINDS={
    "de-2026":{2:("services",),16:("de_consultancy",)},
    "gb-2026":{1:("services",),2:("services",)}, # once_sent attests an already delivered external invoice
    "ie-2026":{1:("services","ie_mgmt"),2:("services","ie_mgmt")},
    "nz-2026":{1:("services","nz_b2b_tsi"),2:("services","nz_b2b_tsi")},
    "mt-2026":{1:("services","mt_it_support"),2:("services","mt_it_support")},
}


class Unresolved(Exception):pass
class DemoThrottled(Exception):pass


def demo_expiry(created):
    try:
        stamp=datetime.datetime.fromisoformat(created.replace("Z","+00:00"))
        if stamp.tzinfo is None:raise ValueError
        return stamp.timestamp()+3600
    except (AttributeError,ValueError,OverflowError):
        raise PermissionError("Invalid demo account creation time") from None


def check_demo_expiry(expires_at):
    if expires_at is not None and time.time()>=expires_at:
        raise PermissionError("Demo expired")


def canonical(value):
    return json.dumps(value,ensure_ascii=False,sort_keys=True,separators=(",",":"),allow_nan=False).encode()


def digest(value):return hashlib.sha256(canonical(value)).hexdigest()
def rid(parts):return digest(parts)[:36]


def integer(value,minimum=1,maximum=2147483647):
    if type(value) is not int or not minimum<=value<=maximum:raise ValueError("Invalid exact identity")
    return value


def token(value):
    if type(value) is not str or not re.fullmatch(r"[a-zA-Z0-9._-]{1,128}",value):
        raise ValueError("Invalid idempotency token")
    return value


def civil_date(value):
    try:
        if datetime.date.fromisoformat(value).isoformat() == value:
            return value
    except (ValueError, TypeError):
        pass
    raise ValueError("Invalid accounting date")


def closure_boundary(row, previous):
    end = civil_date(row.get("closed_through"))
    if row.get("previous_through", "") != previous or end <= previous:
        raise ValueError("Closure does not advance the prior boundary")
    # The client clock is descriptive. The immutable server revision records
    # the authenticated owner generation and the actual commit time.
    stamp = row.get("recorded_utc", "")
    if not re.fullmatch(r"[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z", stamp) or row.get("actor"):
        raise ValueError("Invalid closure time or client-supplied actor")
    datetime.datetime.fromisoformat(stamp[:-1])
    return end


def require_statement_account(profile, row):
    """Only the domestic own IBAN and label for the local V08 preview."""
    layouts = {"de-2026": r"DE[0-9]{20}", "gb-2026": r"GB[0-9]{2}[A-Z]{4}[0-9]{14}",
               "ie-2026": r"IE[0-9]{2}[A-Z]{4}[0-9]{14}",
               "mt-2026": r"MT[0-9]{2}[A-Z]{4}[0-9]{5}[A-Z0-9]{18}"}
    if (profile not in layouts or row.get("organization_id") != 1
            or any(v for k, v in row.items() if k not in ("id", "organization_id", "name", "number"))):
        raise ValueError("Only an own base-currency account is supported")
    iban = row.get("number", "").replace(" ", "")
    if not re.fullmatch(layouts[profile], iban):
        raise ValueError("Expected domestic IBAN")
    expanded = "".join(str(int(c, 36)) for c in iban[4:] + iban[:4])
    if int(expanded) % 97 != 1:
        raise ValueError("Invalid IBAN checksum")


def native_data(row,fields):
    # Null from an optional typed database column means omitted native field,
    # not false/zero/empty string. Exact native output preserves the distinction.
    metadata={"$id","$createdAt","$updatedAt","$permissions","$databaseId","$tableId","$sequence","book_key","seed_key","ord"}
    if any(k not in fields and k not in metadata and v is not None for k,v in row.items()):
        raise ValueError("Stored row has unsupported native fields")
    return {k:v for k,v in row.items() if k in fields and v is not None}


class Store:
    def __init__(self,db,identity,schema=None,approved_seeds=(),max_open_rows=256,demo_expires_at=None,provider_endpoint=FRANKFURT,demo_profile=None):
        self.db,self.identity=db,identity
        self.schema=load_schema() if schema is None else schema
        self.schema_hash=digest(self.schema)
        self.max_open_rows=integer(max_open_rows,1,1000)
        self.approved_seeds=frozenset(approved_seeds)
        self.demo_expires_at=demo_expires_at
        if (demo_expires_at is None and demo_profile is not None) or (demo_expires_at is not None and demo_profile not in REVIEWED_DEMO_PROFILES):
            raise PermissionError("Exact reviewed demo profile required")
        self.demo_profile=demo_profile
        self.provider_endpoint=provider_endpoint
    def _demo_check(self):
        check_demo_expiry(self.demo_expires_at)
    def _name(self,name):
        self._demo_check()
        if is_demo_name(name)!=(self.demo_expires_at is not None):
            raise PermissionError("Book namespace unavailable in this session")
        profile=profile_for_name(name,self.demo_profile)
        require_storage(profile,self.provider_endpoint,self.demo_expires_at is not None)
        return profile
    def _book(self,account,key,action="publish"):
        self._demo_check()
        record=self.identity.resolve_book(account,key,action)
        if (record.get("name_hash")==DEMO_BOOK_HASH)!=(self.demo_expires_at is not None):
            raise PermissionError("Book namespace unavailable in this session")
        profile=record.get("profile")
        if self.demo_profile is not None and profile!=self.demo_profile:raise PermissionError("Demo profile mismatch")
        require_storage(profile,self.provider_endpoint,self.demo_expires_at is not None)
        return key,record["owner_generation"],profile
    def _check(self,row,book,seed=None):
        if row.get("$permissions")!=[] or row.get("book_key")!=book or (seed is not None and row.get("seed_key")!=seed):
            raise PermissionError("Unexpected private row ownership")
    def _head(self,book):
        rows=self.db.list("n_revisions",{"book_key":book},("revision","DESC"),1)
        if not rows:return None
        row=rows[0];self._check(row,book);n=integer(row["revision"])
        if row["$id"]!=rid(["revision",book,n]):raise ValueError("Invalid revision slot")
        return row
    def _receipt(self,book,t):
        rows=self.db.list("n_revisions",{"book_key":book,"token_hash":digest(t)},None,2)
        if len(rows)>1:raise ValueError("Duplicate receipt")
        if not rows:return None
        row=rows[0];self._check(row,book)
        if row["$id"]!=rid(["revision",book,integer(row["revision"])]) or row["token_hash"]!=digest(t):
            raise ValueError("Invalid receipt identity")
        return row
    def _meta(self,head,profile):
        meta=json.loads(head["root"])
        if set(meta)!={"root","counts","profile","contract_schema"} or meta["profile"]!=profile or type(meta["counts"]) is not dict or meta["contract_schema"]!=self.schema_hash:
            raise ValueError("Invalid or unqualified fresh-schema book metadata")
        version=current_cloud_root(meta["root"],self.schema)
        fields=schema_for(version,self.schema)
        if set(meta["counts"])!=set(fields) or any(type(n) is not int or n<0 for n in meta["counts"].values()) or meta["counts"]["organizations"]!=1:
            raise ValueError("Invalid table count")
        return meta,version,fields
    def _row(self,book,seed,t,n,fields):
        row=self.db.get("n_"+t,rid(["row",book,seed,t,n]))
        if row is None:return None
        self._check(row,book,seed)
        if row["$id"]!=rid(["row",book,seed,t,n]) or integer(row["id"])!=n:
            raise ValueError("Invalid native row identity")
        integer(row["ord"])
        return row
    def _revision_data(self,book,seed,n,t,request_hash,meta,delta,actor):
        return {"book_key":book,"seed_key":seed,"revision":n,"token_hash":digest(t),
                "request_hash":request_hash,"root":canonical(meta).decode(),
                "delta":canonical(delta).decode(),"actor_generation":actor}
    def _result(self,receipt,fingerprint,actor,profile):
        if receipt is None:raise Unresolved("Publication not acknowledged; exact retry or reopen")
        # Even an idempotent receipt must belong to a complete current book.
        self._meta(receipt,profile)
        if receipt["request_hash"]!=fingerprint or receipt.get("actor_generation")!=actor:raise Conflict("Receipt token reused with different content")
        return {"b":receipt["book_key"],"r":receipt["revision"]}
    def seed(self,account,name,t,snapshot):
        """Fresh explicit seed from native data; no cloud migration or old book interpretation."""
        profile=self._name(name);token(t)
        if set(snapshot)!={"root","tables"} or type(snapshot["tables"]) is not dict:
            raise ValueError("Invalid native seed")
        version=current_cloud_root(snapshot["root"],self.schema);fields=schema_for(version,self.schema)
        if set(snapshot["tables"])!=set(fields):raise ValueError("Cloud requires all current native tables")
        if type(snapshot["tables"]["organizations"]) is not list or len(snapshot["tables"]["organizations"])!=1:
            raise PermissionError("Exactly one profile-bound own organization required")
        # Canonical binary64 JSON spelling is identical for approved native XML
        # and Lua/JSON snapshots; only schema DOUBLE fields are normalized.
        # This never rounds native int64 or permits an inexact integer double.
        snapshot=deepcopy(snapshot)
        # Validate all rows before registry or staged data writes.
        counts={}
        for table,rows in snapshot["tables"].items():
            if type(rows) is not list:raise ValueError("Invalid native table")
            ids=set()
            for row in rows:
                validate_row(table,row,version,self.schema)
                if table=="organizations":require_organization(profile,row)
                # No cloud advance-reference workflow is qualified. A fresh
                # committed book pins this invariant to the generated contract.
                if table=="documents" and row.get("advance_invoice_refs"):
                    raise ValueError("Advance invoice references are not qualified for cloud books")
                for k,v in row.items():
                    if fields[table][k]["type"]=="double":row[k]=native_double(v)
                if row["id"] in ids:raise ValueError("Duplicate native row identity")
                ids.add(row["id"])
            counts[table]=len(rows)
        if sum(counts.values())>(DEMO_MAX_ROWS if self.demo_expires_at is not None else 1000):
            raise ValueError("Seed exceeds qualified preview bound")
        # Existing financial history is not trusted merely because the owner
        # can upload typed rows. Fresh reviewed demo seed or genuinely empty
        # master-data setup only; no arbitrary historical import/migration.
        if (self.demo_expires_at is not None or any(rows for t,rows in snapshot["tables"].items() if t not in MASTER)) and digest(snapshot) not in self.approved_seeds:
            raise ValueError("Historical seed requires independently reviewed source")
        self._demo_check();self.identity.register(account)
        try:book=self.identity.create_book(account,name,self.demo_profile)
        except Conflict:
            book=self.identity.find_book(account,name,self.demo_profile)
            if book is None:raise
        book,actor,stored_profile=self._book(account,book)
        if stored_profile!=profile:raise PermissionError("Book profile mismatch")
        request_hash=digest(["seed-v5",self.schema_hash,actor,snapshot])
        existing=self._receipt(book,t)
        if existing:return self._result(existing,request_hash,actor,profile)
        if self._head(book):raise Conflict("Book already published")
        seed=digest([book,t,request_hash])
        intent_id=rid(["seed-intent",book])
        intent={"book_key":book,"seed_key":seed,"token_hash":digest(t),"request_hash":request_hash,"actor_generation":actor}
        self._demo_check();existing_intent=self.db.get("n_seed_intents",intent_id)
        if existing_intent is None:
            try:existing_intent=self.db.create("n_seed_intents",intent_id,intent)
            except (Conflict,Unresolved,ConnectionError,TimeoutError):existing_intent=self.db.get("n_seed_intents",intent_id)
        if not existing_intent or existing_intent.get("$permissions")!=[] or any(existing_intent.get(k)!=v for k,v in intent.items()):
            raise Conflict("Book seed intent differs; retry exact reviewed seed only")
        for table,rows in snapshot["tables"].items():
            self._demo_check()
            staged=[{"$id":rid(["row",book,seed,table,row["id"]]),"$permissions":[],
                     "book_key":book,"seed_key":seed,"ord":(i+1)*1024,**row}
                    for i,row in enumerate(rows)]
            if not staged:continue
            existing_rows=self.db.all("n_"+table,{"book_key":book,"seed_key":seed},("ord","ASC"))
            actual_by_id={}
            intended={data["$id"]:data for data in staged}
            for data in existing_rows:
                self._check(data,book,seed)
                expected=intended.get(data["$id"])
                if expected is None or any(data.get(k)!=v for k,v in expected.items()):
                    raise Conflict("Seed content changed")
                if data["$id"] in actual_by_id:raise ValueError("Duplicate staged native row")
                actual_by_id[data["$id"]]=data
            missing=[data for data in staged if data["$id"] not in actual_by_id]
            for i in range(0,len(missing),MAX_SEED_BATCH):
                self._demo_check();batch=missing[i:i+MAX_SEED_BATCH]
                try:self.db.bulk_create("n_"+table,batch)
                except (Conflict,Unresolved,ConnectionError,TimeoutError):
                    current={r["$id"]:r for r in self.db.all("n_"+table,{"book_key":book,"seed_key":seed},("ord","ASC"))}
                    for data in batch:
                        actual=current.get(data["$id"])
                        if actual is None or any(actual.get(k)!=v for k,v in data.items()):
                            raise Unresolved("Seed stage not acknowledged")
        # Verify exact staged generation by indexed rows before publication.
        for table,rows in snapshot["tables"].items():
            actual=self.db.all("n_"+table,{"book_key":book,"seed_key":seed},("ord","ASC"))
            for r in actual:
                self._check(r,book,seed)
                native=native_data(r,fields[table]);validate_row(table,native,version,self.schema)
                if r["$id"]!=rid(["row",book,seed,table,native["id"]]):raise ValueError("Invalid staged identity")
            if [native_data(r,fields[table]) for r in actual]!=rows:
                raise ValueError("Incomplete staged native table")
            if [r["ord"] for r in actual]!=[(i+1)*1024 for i in range(len(rows))]:
                raise ValueError("Incorrect staged row order")
        meta={"root":snapshot["root"],"counts":counts,"profile":profile,"contract_schema":self.schema_hash}
        data=self._revision_data(book,seed,1,t,request_hash,meta,{"op":"seed","source_hash":request_hash},actor)
        self._demo_check()
        try:self.db.create("n_revisions",rid(["revision",book,1]),data)
        except (Conflict,Unresolved,ConnectionError,TimeoutError):
            return self._result(self._receipt(book,t),request_hash,actor,profile)
        return {"b":book,"r":1}
    def _ordered_rows(self,book,seed,table,count,version,fields):
        """Read a complete native table from this book and seed, in saved order."""
        out=[]
        if count:
            rows=self.db.all("n_"+table,{"book_key":book,"seed_key":seed},("ord","ASC"))
            if len(rows)!=count:raise ValueError("Incorrect native row count")
            ids=set();last=0
            for row in rows:
                self._check(row,book,seed)
                data=native_data(row,fields[table]);validate_row(table,data,version,self.schema)
                order=integer(row["ord"])
                if data["id"] in ids or order<=last or row["$id"]!=rid(["row",book,seed,table,data["id"]]):
                    raise ValueError("Invalid native order")
                ids.add(data["id"]);last=order;out.append({"o":order,"v":data})
        return out

    def _period_close(self,book,seed,fields,old,new,version,profile,counts,patch):
        if self.demo_expires_at is not None or profile not in ("de-2026","gb-2026","ie-2026","mt-2026"):
            raise ValueError("Period close unavailable for this book")
        step=counts["period_closures"]+1
        if set(new)!={("period_locks",1),("period_closures",step)}:
            raise ValueError("Close requires only one boundary and the next closure")
        expected={"period_locks":("u" if step>1 else "c",1024),"period_closures":("c",step*1024)}
        for table,_,action,values,*_ in patch:
            wanted,order=expected[table]
            if action!=wanted or (action=="c" and values.get("ord")!=order):
                raise ValueError("Invalid closure action or order")
        lock=old["period_locks",1]
        previous=self._boundary(lock,counts)
        history=self._ordered_rows(book,seed,"period_closures",step-1,version,fields)
        self._check_history(history,previous)
        end=closure_boundary(new["period_closures",step],previous)
        if new["period_locks",1].get("closed_through")!=end:
            raise ValueError("Closure differs from the period boundary")
        for item in self._ordered_rows(book,seed,"documents",counts["documents"],version,fields):
            doc=item["v"]
            if civil_date(doc.get("date"))<=end and doc.get("posted") is not True:
                raise ValueError("Unposted document blocks accounting close")

    @staticmethod
    def _check_history(history,boundary):
        prior=""
        for index,item in enumerate(history,1):
            if item["v"]["id"]!=index or item["o"]!=index*1024:
                raise ValueError("Invalid closure sequence")
            prior=closure_boundary(item["v"],prior)
        if prior!=boundary:
            raise ValueError("Closure history differs from the active lock")

    @staticmethod
    def _boundary(lock,counts):
        if counts["period_locks"]!=int(lock is not None) or bool(counts["period_closures"])!=(lock is not None):
            raise ValueError("Ambiguous period lock evidence")
        return civil_date(lock.get("closed_through")) if lock else ""

    def open(self,account,name):
        profile=self._name(name)
        book=self.identity.find_book(account,name,self.demo_profile)
        if not book:raise KeyError("Private book not found")
        book,actor,stored_profile=self._book(account,book,"read")
        if stored_profile!=profile:raise PermissionError("Book profile mismatch")
        head=self._head(book)
        if head is None:raise KeyError("Private book has no committed seed")
        meta,version,fields=self._meta(head,profile);seed=head["seed_key"]
        paged=sum(meta["counts"].values())>self.max_open_rows
        tables={}
        for t,count in meta["counts"].items():
            if paged and t not in PERIOD_TABLES:continue
            tables[t]=self._ordered_rows(book,seed,t,count,version,fields)
            if t=="organizations":
                for item in tables[t]:require_organization(profile,item["v"])
        if self.demo_expires_at is None:
            locks=tables["period_locks"]
            if locks and (locks[0]["v"]["id"]!=1 or locks[0]["o"]!=1024):
                raise ValueError("Unexpected period lock identity")
            boundary=self._boundary(locks[0]["v"] if locks else None,meta["counts"])
            self._check_history(tables["period_closures"],boundary)
        after=self._head(book)
        if not after or after["$id"]!=head["$id"]:raise Conflict("Book changed during read; reopen")
        self._demo_check()
        if paged:return {"b":book,"r":head["revision"],"root":meta["root"],"counts":meta["counts"]}
        result={"b":book,"r":head["revision"],"root":meta["root"],"tables":tables}
        if len(canonical(result))>768*1024:return {"b":book,"r":head["revision"],"root":meta["root"],"counts":meta["counts"]}
        return result
    def page(self,account,b,r,t,after=None):
        """Bounded current typed page scoped to an exact open revision."""
        integer(r)
        if after is not None:integer(after)
        book,_,profile=self._book(account,b,"read")
        head=self._head(book)
        if not head or head["revision"]!=r:raise Conflict("Book changed during read; reopen")
        meta,version,fields=self._meta(head,profile);seed=head["seed_key"]
        if t not in meta["counts"]:raise ValueError("Table absent in native root")
        cursor=None;last_ord=0
        if after is not None:
            row=self._row(book,seed,t,after,fields)
            if row is None:raise ValueError("Unknown table cursor")
            cursor=row["$id"];last_ord=integer(row["ord"])
        raw=self.db.page("n_"+t,{"book_key":book,"seed_key":seed},("ord","ASC"),24,cursor)
        result=[]
        for rdata in raw:
            self._check(rdata,book,seed)
            item=native_data(rdata,fields[t]);validate_row(t,item,version,self.schema)
            if t=="organizations":require_organization(profile,item)
            order=integer(rdata["ord"])
            if order<=last_ord or rdata["$id"]!=rid(["row",book,seed,t,item["id"]]):
                raise ValueError("Invalid native page order/identity")
            last_ord=order;result.append({"o":order,"v":item})
        after_head=self._head(book)
        if not after_head or after_head["$id"]!=head["$id"]:raise Conflict("Book changed during read; reopen")
        self._demo_check()
        response={"rows":result}
        if len(canonical(response))>768*1024:raise ValueError("Page exceeds response bound")
        return response

    def save(self,account,b,r,t,p,h=None):
        """One compact RPC. p rows: [table, native id, action, field patch].
        New row create includes 'ord' and all native fields except id. Update
        never changes id/ord; delete includes an empty patch.
        """
        integer(r,1,2147483646);token(t)
        self._demo_check()
        limit=DEMO_MAX_DATA_OPS if self.demo_expires_at is not None else getattr(self.db,"max_data_ops",MAX_DATA_OPS)
        if type(p) is not list or not 1<=len(p)<=limit:
            raise ValueError("Bounded atomic save required")
        if len(canonical(p))>128*1024:raise ValueError("Atomic patch too large")
        seen=set();has_defaults=False
        for change in p:
            if type(change) is not list or len(change) not in (4,5):raise ValueError("Malformed patch")
            table,n,action,values=change[:4]
            integer(n)
            if type(table) is not str or table not in self.schema["tables"] or action not in ("c","u","d") or type(values) is not dict or (table,n) in seen:
                raise ValueError("Invalid patch row")
            if len(change)==5:
                has_defaults=True
                zeros=change[4]
                if action!="c" or type(zeros) is not list or any(type(i) is not int or i<1 for i in zeros) or len(set(zeros))!=len(zeros):
                    raise ValueError("Invalid explicit default field ordinals")
            seen.add((table,n))
            if "id" in values or (action!="c" and "ord" in values) or (action=="d" and values):
                raise ValueError("Native identity/order immutable")
        if (has_defaults and h!=self.schema_hash) or (not has_defaults and h is not None):
            raise ValueError("Compressed field ordinals require matching generated schema digest")
        book,actor,profile=self._book(account,b)
        fingerprint=digest(["save-v5",book,actor,r,p,h])
        head=self._head(book)
        if not head or head["revision"]!=r:
            receipt=self._receipt(book,t)
            if receipt:return self._result(receipt,fingerprint,actor,profile)
            raise Conflict("Stale book revision")
        meta,version,fields=self._meta(head,profile);seed=head["seed_key"]
        prior_counts=deepcopy(meta["counts"])
        if self.demo_expires_at is not None:
            if r>=DEMO_MAX_REVISIONS or sum(meta["counts"].values())+sum(c[2]=="c" for c in p)>DEMO_MAX_ROWS:
                raise PermissionError("Demo revision or row limit reached")
            try:
                stamp=datetime.datetime.fromisoformat(head["$createdAt"].replace("Z","+00:00"))
                if stamp.tzinfo is None:raise ValueError
                last=stamp.timestamp()
            except (KeyError,AttributeError,ValueError,OverflowError):
                raise PermissionError("Invalid demo revision timestamp") from None
            if time.time()<last+DEMO_MIN_SAVE_SECONDS:raise DemoThrottled("Demo save rate limited")
        old,new,ops,delta={},{},[],[]; created_ord=set()
        for change in p:
            table,n,action,values=change[:4]
            values=deepcopy(values)
            if table not in fields:raise ValueError("Native table not in book version")
            if table not in SUPPORTED:raise ValueError("Native operation not qualified by preview")
            if table=="bank_accounts":
                # This is a separate one-time setup, never a seed/import, a
                # payment or an edit of historical bank evidence.
                if (self.demo_expires_at is not None or len(p)!=1 or action!="c" or n!=1
                        or prior_counts[table]!=0):
                    raise ValueError("Only initial own account setup is supported")
                org=self._row(book,seed,"organizations",1,fields)
                if not org:raise ValueError("Own organization unavailable")
                require_organization(profile,org)
            if len(change)==5:
                # Ordinals are generated from the effective native schema's
                # sorted field names. These mark *present* typed zero/defaults,
                # never silently omitted fields. Unknown or colliding ordinal
                # is rejected, and explicit absent/null differs from present zero.
                names=sorted(k for k in fields[table] if k!="id")
                for i in change[4]:
                    if i>len(names) or names[i-1] in values:raise ValueError("Invalid or duplicate default field")
                    k=names[i-1];kind=fields[table][k]["type"]
                    values[k]="" if kind in ("string","date") else False if kind=="boolean" else 0
            if action=="d" and (table not in ("documents","doc_lines") or profile not in DRAFT_SERVICE_KINDS):raise ValueError("Only ordinary exact draft deletion is qualified; retain existing records")
            current=self._row(book,seed,table,n,fields)
            key=(table,n)
            if action=="c":
                if table=="organizations":raise PermissionError("Additional own organizations not qualified")
                if current is not None or "ord" not in values:raise Conflict("Native row already exists or missing order")
                order=integer(values["ord"])
                if (table,order) in created_ord:raise ValueError("Duplicate new order")
                created_ord.add((table,order))
                data={"id":n,**{k:v for k,v in values.items() if k!="ord"}}
                validate_row(table,data,version,self.schema)
                if table=="organizations":require_organization(profile,data)
                if table=="bank_accounts":require_statement_account(profile,data)
                if table in GATED:raise ValueError("New regulated/native archive evidence not yet qualified")
                # Existing stable order index cannot have duplicate ordinals.
                # Unique book/seed/ord index is required by schema.
                old[key]=None;new[key]=data
                ops.append(("create","n_"+table,rid(["row",book,seed,table,n]),
                            {"book_key":book,"seed_key":seed,"ord":order,**data}))
                delta.append([table,n,"c",{"ord":order,"after":data}]);meta["counts"][table]=meta["counts"].get(table,0)+1
            else:
                if current is None:raise Conflict("Native row missing")
                before=native_data(current,fields[table]);validate_row(table,before,version,self.schema)
                if table=="organizations":require_organization(profile,before)
                old[key]=before
                if table in PROTECTED or table in GATED:raise ValueError("Protected native evidence cannot change")
                if action=="d":
                    new[key]=None
                    ops.append(("delete","n_"+table,current["$id"],None))
                    delta.append([table,n,"d",{"ord":current["ord"],"before":before}]);meta["counts"][table]-=1
                else:
                    after=deepcopy(before);changed={}
                    for k,v in values.items():
                        if k not in fields[table]:raise ValueError("Unknown native field")
                        if v is None:
                            if k not in before:raise ValueError("Unchanged field omission")
                            after.pop(k,None)
                        else:
                            if k in before and type(before[k]) is type(v) and before[k]==v:raise ValueError("Unchanged field sent")
                            after[k]=v
                        changed[k]={"before":before.get(k),"after":v}
                    if not changed:raise ValueError("Empty field patch")
                    validate_row(table,after,version,self.schema)
                    if table=="organizations":require_organization(profile,after)
                    new[key]=after
                    ops.append(("update","n_"+table,current["$id"],values))
                    delta.append([table,n,"u",changed])
        if any(table in PERIOD_TABLES for table,_ in new):
            self._period_close(book,seed,fields,old,new,version,profile,prior_counts,p)
        else:
            self._validate_transition(book,seed,fields,old,new,version,profile,prior_counts)
        data=self._revision_data(book,seed,r+1,t,fingerprint,meta,{"rows":delta},actor)
        ops.append(("create","n_revisions",rid(["revision",book,r+1]),data))
        self._demo_check()
        try:
            if self.demo_expires_at is not None:self.db.atomic(ops,expires_at=self.demo_expires_at)
            else:self.db.atomic(ops)
        except (Conflict,Unresolved,ConnectionError,TimeoutError):
            receipt=self._receipt(book,t)
            if receipt:return self._result(receipt,fingerprint,actor,profile)
            current=self._head(book)
            if current and current["revision"]!=r:raise Conflict("Stale book revision")
            raise Unresolved("Atomic save unresolved; reopen or retry exact token")
        return {"b":book,"r":r+1}
    def _validate_transition(self,book,seed,fields,old,new,version,profile,prior_counts):
        cache={}
        def prior(table,i):
            key=(table,i)
            if key in old:return old[key]
            if key not in cache:
                row=self._row(book,seed,table,i,fields)
                cache[key]=native_data(row,fields[table]) if row else None
            return cache[key]
        def current(table,i):
            return new[(table,i)] if (table,i) in new else prior(table,i)
        affected_docs=set()
        posted_new=set()
        revisions_new={}
        for (table,n),after in new.items():
            before=old[table,n]
            if table=="documents":
                affected_docs.add(n)
                if before and before.get("posted") is True:raise ValueError("Existing posted document protected")
                if after and (after.get("correction_of",0) or after.get("bank_transaction") or after.get("bank_amount") or after.get("advance_invoice_refs")):
                    raise ValueError("New correction/bank/advance operation not yet qualified")
                if after and after.get("posted") is True:
                    posted_new.add(n)
            if table=="posting_revisions" and after is not None:
                source=after.get("document_id")
                if not source or after.get("action")!="post":raise ValueError("Unsupported posting revision")
                if source not in {i for t,i in new if t=="documents"}:raise ValueError("Posting requires document change")
                revisions_new[n]=source
        for (table,n),after in new.items():
            before=old[table,n]
            if table in CHILDREN:
                if before and after and before.get("document_id")!=after.get("document_id"):
                    raise ValueError("Moving native source/journal rows between documents is not qualified")
                for row in (before,after):
                    if row is None:continue
                    docid=row.get("document_id")
                    if not docid:raise ValueError("Missing linked document")
                    affected_docs.add(docid)
                    olddoc=prior("documents",docid)
                    if olddoc and olddoc.get("posted") is True:raise ValueError("Prior posted group protected")
                    if after and not current("documents",docid):raise ValueError("Unknown linked document")
                if table=="entries" and (not after or after.get("document_id") not in posted_new):
                    raise ValueError("Raw journal changes require new captured post")
            if table in ("revision_entries","revision_lines"):
                if not after or after.get("revision_id") not in revisions_new:raise ValueError("Historical captured posting group protected")
        # No private bookkeeping period can be bypassed.
        if affected_docs:
            boundary=self._boundary(prior("period_locks",1),prior_counts)
            for i in affected_docs:
                for d in (prior("documents",i),current("documents",i)):
                    if d and boundary and civil_date(d.get("date"))<=boundary:
                        raise ValueError("Closed accounting period")
        # Generic exact posting evidence correspondence, NOT a second country
        # tax engine. The reviewed preview accepts only single exact-money
        # ordinary new posted groups; no standalone journal/stock/import writes.
        if set(revisions_new.values())!=posted_new or len(revisions_new)!=len(posted_new):
            raise ValueError("New posted documents require distinct captured post revision")
        def defaults(table,k,value):
            if value is not None:return value
            kind=fields[table][k]["type"]
            return "" if kind in ("string","date") else False if kind=="boolean" else 0
        def equivalent(table,left,right,keys):
            return all(defaults(table,k,left.get(k))==defaults(table,k,right.get(k))for k in keys)
        header_keys={"doc_type_id","date","number","amount","vat","total","amount_minor","vat_minor","total_minor","exact_money"}
        gl_keys=set(fields["revision_entries"])-{"id","revision_id"}
        line_keys=set(fields["revision_lines"])-{"id","revision_id","source_line_id"}
        def group(table,doc,parent="document_id"):
            if table not in fields:return {}
            rows={};cursor=None;last=0
            while True:
                batch=self.db.page("n_"+table,{"book_key":book,"seed_key":seed,parent:doc},("id","ASC"),24,cursor)
                if not batch:break
                for item in batch:
                    self._check(item,book,seed)
                    n=integer(item["id"]);integer(item["ord"])
                    if n<=last or item["$id"]!=rid(["row",book,seed,table,n]) or item.get(parent)!=doc:
                        raise ValueError("Invalid native affected group")
                    row=native_data(item,fields[table]);validate_row(table,row,version,self.schema)
                    rows[n]=row;last=n
                    if len(rows)>MAX_DATA_OPS:raise ValueError("Affected posting group exceeds qualification bound")
                cursor=batch[-1]["$id"]
            return rows
        def overlay(table,doc,existing):
            rows=dict(existing)
            for (name,n),row in new.items():
                if name!=table:continue
                if row and row.get("document_id")==doc:rows[n]=row
                elif n in rows:rows.pop(n)
            return rows
        deleted_docs={n for (t,n),row in new.items() if t=="documents" and row is None}
        deleted_lines={n for (t,n),row in new.items() if t=="doc_lines" and row is None}
        if deleted_docs or deleted_lines:
            # Only a self-contained edit/delete of an ordinary never-posted
            # draft. Do not mix with posting, other documents or master writes.
            targets=deleted_docs|{old["doc_lines",n].get("document_id") for n in deleted_lines}
            if not all(type(i) is int and i>0 for i in targets):raise ValueError("Invalid draft deletion parent")
            for (t,n),row in new.items():
                if t=="documents" and n in targets:continue
                if t=="doc_lines" and all(v is None or v.get("document_id") in targets for v in (row,old[t,n])):continue
                raise ValueError("Mixed draft deletion operation not qualified")
            if posted_new or revisions_new:raise ValueError("Draft deletion cannot be combined with posting")
            def references(table,key,ids,extra=None):
                if not ids or not prior_counts[table]:return
                filters={"book_key":book,"seed_key":seed,**(extra or {})}
                # An exact match is sufficient to refuse. Generated fresh
                # indexes prefix every predicate with the private namespace.
                matches=self.db.matches("n_"+table,filters,key,sorted(ids))
                for item in matches:
                    self._check(item,book,seed);n=integer(item["id"]);integer(item["ord"])
                    if item["$id"]!=rid(["row",book,seed,table,n]):
                        raise ValueError("Invalid draft reference identity")
                    row=native_data(item,fields[table]);validate_row(table,row,version,self.schema)
                    if row.get(key) not in ids or any(row.get(k)!=v for k,v in (extra or {}).items()):
                        raise ValueError("Invalid draft reference result")
                    raise ValueError("Draft has retained document or line reference evidence")
            # No advance reference can exist in this exact fresh-schema head:
            # seed and every document save reject the unqualified text field.
            # All other reverse-reference checks are independent of book size.
            for table,keys in (("documents",("correction_of",)),("stock_operations",("document_id",)),
                               ("reversal_links",("original_id","reversal_id")),
                               ("issued_originals",("document_id",)),("supplier_originals",("document_id",)),
                               ("import_document_details",("document_id",)),("revision_bank_allocations",("invoice_id",)),
                               ("posting_revisions",("document_id",)),("entries",("document_id",)),
                               ("asset_lines",("document_id",)),("payroll_lines",("document_id",)),
                               ("bank_allocations",("document_id","invoice_id"))):
                for key in keys:references(table,key,targets)
            references("import_sources","record_id",targets,{"table_name":"documents"})
            references("import_sources","record_id",deleted_lines,{"table_name":"doc_lines"})
            if prior_counts["import_attachments"] or prior_counts["import_attachment_chunks"]:
                # Import attachment ownership is a separate external GUID, not
                # a native ID. Without a trusted owner-link witness refuse.
                raise ValueError("Draft deletion not qualified with imported attachments")
            references("revision_lines","source_line_id",deleted_lines)
            references("entries","source_line",deleted_lines)

            def ordinary(row):
                if not row or row.get("doc_type_id") not in DRAFT_SERVICE_KINDS[profile] or row.get("posted",False) is not False or row.get("exact_money") is not True:
                    raise ValueError("Only never-posted ordinary exact invoice drafts may be deleted")
                if row.get("supply_kind") not in DRAFT_SERVICE_KINDS[profile][row["doc_type_id"]] or row.get("tax_scheme")!="ordinary":
                    raise ValueError("Only ordinary reviewed service draft kinds qualified")
                if any(row.get(k) for k in ("correction_of","advance_invoice_refs","import_source","source_posted_state",
                       "bank_account_id","bank_transaction","bank_amount","payment_reference","shipment_reference",
                       "warehouse_id","currency_id","discount_terms")):
                    raise ValueError("Draft contains unsupported linked evidence")
                try:
                    date=row.get("date","")
                    if datetime.date.fromisoformat(date).isoformat()!=date:raise ValueError("Noncanonical date")
                except (TypeError,ValueError):raise ValueError("Invalid draft date") from None
            def exact_totals(doc,lines):
                totals={k:0 for k in ("amount_minor","vat_minor","total_minor")}
                for line in lines.values():
                    item=prior("items",line.get("item_id",0)) if line.get("item_id") else None
                    if not item or item.get("kind")!="service":raise ValueError("Only service draft lines qualified")
                    if any(line.get(k) for k in ("commodity_code","customs_reference","origin_code","origin_name",
                             "is_traceable","tracking_quantity","tracking_unit_code","tracking_unit_name","tracking_value")):
                        raise ValueError("Draft contains unsupported goods/trace evidence")
                    for k in totals:
                        v=line.get(k,0)
                        if type(v) is not int or v<0 or line.get(k.removesuffix("_minor"),0)!=v/100:
                            raise ValueError("Invalid exact draft line amounts")
                        totals[k]+=v
                    if line.get("amount_minor",0)+line.get("vat_minor",0)!=line.get("total_minor",0):
                        raise ValueError("Draft line composition inconsistent")
                if any(doc.get(k,0)!=v or doc.get(k.removesuffix("_minor"),0)!=v/100 or v>9223372036854775807 for k,v in totals.items()):
                    raise ValueError("Draft header differs from remaining exact lines")
            for doc in targets:
                before=prior("documents",doc);after=current("documents",doc)
                ordinary(before)
                lines=group("doc_lines",doc)
                exact_totals(before,lines)
                remaining=overlay("doc_lines",doc,lines)
                if doc in deleted_docs:
                    if remaining:raise ValueError("Draft deletion must remove every source line")
                else:
                    ordinary(after)
                    if after["doc_type_id"]!=before["doc_type_id"] or after["date"]!=before["date"]:
                        raise ValueError("Draft deletion cannot change type/date")
                    exact_totals(after,remaining)

        for rev,doc in revisions_new.items():
            source=current("documents",doc);capture=new["posting_revisions",rev]
            existing=prior("documents",doc)
            draft_lines={};draft_journal={}
            if existing is not None:
                # A historically posted/unposted group is not an ordinary draft.
                # This narrow transition also excludes provisional journals and
                # related bank/payroll/fixed asset work not yet qualified.
                if (group("posting_revisions",doc) or group("asset_lines",doc)
                    or group("payroll_lines",doc) or group("bank_allocations",doc)
                    or group("bank_allocations",doc,"invoice_id")):
                    raise ValueError("Historical or regulated draft group not qualified")
                draft_lines=group("doc_lines",doc);draft_journal=group("entries",doc)
                if draft_journal:raise ValueError("Prior provisional journal not qualified")
            if source.get("exact_money") is not True or capture.get("exact_money") is not True or capture.get("lines_captured") is not True:
                raise ValueError("Only exact-money captured ordinary post qualified")
            if not equivalent("posting_revisions",source,capture,header_keys):
                raise ValueError("Posting header differs from captured revision")
            if source.get("amount_minor",0)+source.get("vat_minor",0)!=source.get("total_minor",0):
                raise ValueError("Stored exact invoice composition is inconsistent")
            journal=list(overlay("entries",doc,draft_journal).values())
            captured=[row for (t,_),row in new.items() if t=="revision_entries" and row and row.get("revision_id")==rev]
            if not journal or not captured or any(not row.get("debit_id") or not row.get("credit_id") or row.get("exact_money") is not True for row in journal):
                raise ValueError("New exact posting lacks balanced captured journal")
            def signature(row):
                return canonical({k:defaults("revision_entries",k,row.get(k)) for k in sorted(gl_keys)})
            if Counter(map(signature,journal))!=Counter(map(signature,captured)):
                raise ValueError("Captured journal differs from posted journal")
            # A matching capture can repeat the same accounting error. In this
            # ordinary invoice workflow net and tax are posted once, on the
            # document's booking date. Tax-point dates can legitimately differ.
            if (not source.get("date") or any(row.get("date")!=source["date"]
                    or row["debit_id"]==row["credit_id"] for row in journal)
                    or sum(row.get("amount_minor",0) for row in journal)!=source.get("total_minor",0)):
                raise ValueError("Journal does not reconcile to the invoice")
            lines=overlay("doc_lines",doc,draft_lines)
            evidence=[row for (t,_),row in new.items() if t=="revision_lines" and row and row.get("revision_id")==rev]
            if not lines or {row.get("source_line_id") for row in evidence}!=set(lines) or len(evidence)!=len(lines):
                raise ValueError("Missing or duplicate captured source line")
            for row in evidence:
                if not equivalent("revision_lines",lines[row["source_line_id"]],row,line_keys):
                    raise ValueError("Captured source line differs")
                if row.get("amount_minor",0)+row.get("vat_minor",0)!=row.get("total_minor",0):
                    raise ValueError("Inconsistent exact invoice line")
            for k in ("amount_minor","vat_minor","total_minor"):
                if sum(row.get(k,0) for row in lines.values())!=source.get(k,0):
                    raise ValueError("Invoice header differs from exact source-line totals")
