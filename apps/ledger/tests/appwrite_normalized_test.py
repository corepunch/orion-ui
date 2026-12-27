#!/usr/bin/env python3
"""Fresh normalized Appwrite REST/transaction mock. No actual Appwrite."""
import json
import datetime
import time
import sys
import threading
import subprocess
import tempfile
from unittest.mock import patch
import unittest
from copy import deepcopy
from pathlib import Path
from urllib.parse import urlparse,parse_qs
from concurrent.futures import ThreadPoolExecutor

APP=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(APP/"appwrite/normalized"))
from store import Store,Conflict,Unresolved,canonical,digest
from rest import Tables,HTTPFailure
from registry import Registry
from schema import load_schema,parse_native


class FakeREST:
    def __init__(self):
        self.rows={};self.txs={};self.requests=[];self.serial=0
        self.lock=threading.RLock();self.lost_commit=False;self.partial_stage=False;self.barrier=None;self.row_created_at=None
    def _create(self,all_rows,t,row,data):
        if (t,row) in all_rows:raise HTTPFailure(409)
        for (table,_),old in all_rows.items():
            if table!=t:continue
            groups=[]
            if t=="demo_slots":groups=[("identity",)]
            elif t=="books":groups=[("owner_generation","name_hash")]
            elif t=="account_generations":groups=[("generation",)]
            elif t=="n_revisions":groups=[("book_key","revision"),("book_key","token_hash")]
            elif t=="n_seed_intents":groups=[("book_key",)]
            elif t.startswith("n_"):groups=[("book_key","seed_key","id"),("book_key","seed_key","ord")]
            if any(all(old.get(k)==data.get(k) for k in keys)for keys in groups):raise HTTPFailure(409)
        rowdata={"$id":row,"$permissions":[],**deepcopy(data)}
        if self.row_created_at is not None:rowdata["$createdAt"]=self.row_created_at
        if rowdata["$permissions"]!=[]:raise HTTPFailure(403)
        all_rows[t,row]=rowdata
        return rowdata
    def _transaction(self,method,parts,body):
        if len(parts)==3:
            assert method=="POST"
            self.serial+=1;txid=f"tx{self.serial}"
            record={"$id":txid,"status":"pending","operations":0,"staged":[]};self.txs[txid]=record
            return dict(record)
        tx=self.txs[parts[3]]
        if method=="POST":
            assert parts[4]=="operations" and tx["status"]=="pending"
            staged=deepcopy(body["operations"])
            assert 1<=len(staged)<=100
            # Actual TablesDB rejects data:{} on delete before any stage.
            if any(op["action"]=="delete" and "data" in op for op in staged):raise HTTPFailure(400)
            if self.partial_stage:self.partial_stage=False;staged.pop()
            tx["staged"]=staged;tx["operations"]=len(staged)
            return dict(tx)
        if method=="GET":return dict(tx)
        assert method=="PATCH"
        if body.get("rollback"):
            assert tx["status"]=="pending";tx["status"]="rolled_back";return dict(tx)
        assert body.get("commit") is True
        staged=deepcopy(self.rows)
        try:
            for op in tx["staged"]:
                t,row=op["tableId"],op["rowId"]
                if op["action"]=="create":self._create(staged,t,row,op["data"])
                elif op["action"]=="update":
                    if (t,row) not in staged:raise HTTPFailure(409)
                    staged[t,row].update(op["data"])
                elif op["action"]=="delete":
                    if (t,row) not in staged:raise HTTPFailure(409)
                    del staged[t,row]
                else:raise AssertionError(op)
        except HTTPFailure:
            tx["status"]="failed";raise
        self.rows=staged;tx["status"]="committed"
        if self.lost_commit:self.lost_commit=False;raise ConnectionError("Dropped commit reply")
        return dict(tx)
    def __call__(self,method,path,body):
        u=urlparse(path);parts=u.path.split("/")
        self.requests.append((method,path,deepcopy(body)))
        if parts[1:3]==["tablesdb","transactions"]:
            if method=="PATCH" and body.get("commit") and self.barrier:
                self.barrier.wait(timeout=10)
            with self.lock:return self._transaction(method,parts,body)
        assert parts[1:4]==["tablesdb","ledger-normalized-test","tables"]
        t=parts[4]
        with self.lock:
            if method=="GET" and len(parts)==7:
                return deepcopy(self.rows[t,parts[6]]) if (t,parts[6]) in self.rows else self._missing()
            if method=="GET":
                q=parse_qs(u.query);assert q["ttl"]==["0"] and q["total"]==["false"]
                qs=[json.loads(x)for x in q["queries[]"]];out=[deepcopy(x)for (table,_),x in self.rows.items() if table==t]
                limit=24;cursor=None
                for query in qs:
                    m=query["method"]
                    if m=="equal":out=[x for x in out if x.get(query["attribute"]) in query["values"]]
                    elif m=="orderAsc":out.sort(key=lambda x:x[query["attribute"]])
                    elif m=="orderDesc":out.sort(key=lambda x:x[query["attribute"]],reverse=True)
                    elif m=="limit":limit=query["values"][0]
                    elif m=="cursorAfter":cursor=query["values"][0]
                if cursor:out=out[next(i for i,row in enumerate(out)if row["$id"]==cursor)+1:]
                return {"rows":out[:min(limit,8)]}  # forced small pages
            if method=="DELETE":
                if (t,parts[6]) not in self.rows:return self._missing()
                del self.rows[t,parts[6]];return {}
            assert method=="POST"
            if "rows" in body:
                staged=deepcopy(self.rows);out=[]
                for x in body["rows"]:out.append(self._create(staged,t,x["$id"],{k:v for k,v in x.items()if k!="$id"}))
                self.rows=staged;return {"rows":out}
            return self._create(self.rows,t,body["rowId"],body["data"])
    @staticmethod
    def _missing():raise HTTPFailure(404)


ACCOUNT={"$id":"synthetic-a","$createdAt":"2026-12-01T10:00:00.000+00:00","status":True,"email":"a@example.invalid"}


def sample():
    src=APP/"share/configurations/ru-2026/demo.xml"
    raw=src.read_bytes().replace(b"<ib>",b'<ib orion-version="11">',1)
    snapshot=parse_native(raw)
    from schema import schema_for
    for t in schema_for(11):snapshot["tables"].setdefault(t,[])
    return snapshot


class TestNormalized(unittest.TestCase):
    def setUp(self):
        self.rest=FakeREST();self.snapshot=sample()
    def store(self,max_open_rows=256):
        db=Tables(self.rest,"ledger-normalized-test")
        return Store(db,Registry(db),approved_seeds={digest(self.snapshot)},max_open_rows=max_open_rows)
    def seed(self):
        return self.store().seed(ACCOUNT,"ru-2026:Romashka","seed",self.snapshot)
    def test_packaged_entrypoint_import_without_module_path(self):
        # Actual Appwrite runtime loads the file as an entrypoint without its
        # sibling folder on sys.path; runpy in isolated mode reproduces it.
        with tempfile.TemporaryDirectory() as working:
            work=Path(working);package=work/"deployed";source=APP/"appwrite/normalized"
            subprocess.run([sys.executable,"-B",str(source/"package_function.py"),str(package)],
                           check=True,capture_output=True,text=True,cwd=work)
            probe="""
import os,runpy,sys
from pathlib import Path
entry=Path(sys.argv[1]).resolve();directory=entry.parent
assert str(directory) not in sys.path and Path.cwd()!=directory
mod=runpy.run_path(str(entry))
for name in ("store","rest","schema","registry","account_auth","account_portability"):
    assert Path(sys.modules[name].__file__).resolve().parent==directory
assert callable(mod["main"])
os.environ.pop("LEDGER_V5_PREVIEW_ENABLED",None)
class Res:
    def json(self,body,status,headers):return body,status,headers
class Context:res=Res()
assert mod["main"](Context())[:2]==({"error":"not_enabled"},503)
"""
            subprocess.run([sys.executable,"-IB","-c",probe,str(package/"main.py")],
                           check=True,capture_output=True,text=True,cwd=work)
    def test_nz_offshore_profile_policy_and_immutable_country(self):
        # NZ remains selectable as a configuration, but normal Frankfurt
        # storage is blocked before registry creation or any privileged write.
        from storage_policy import require_storage,StorageAuthorizationRequired,FRANKFURT
        from datetime import date
        for endpoint,when in ((FRANKFURT,date(2026,12,25)),(FRANKFURT,date(2026,12,26)),
                              ("https://unknown.cloud.appwrite.io/v1",date(2027,1,1))):
            with self.assertRaises(StorageAuthorizationRequired):require_storage("nz-2026",endpoint,today=when)
        with self.assertRaises(PermissionError):require_storage("nz-2026",FRANKFURT,demo=True)
        require_storage("ru-2026",FRANKFURT,demo=True)
        store=self.store()
        empty={"root":{"orion-version":"11"},"tables":{t:[] for t in self.snapshot["tables"]}}
        nz=deepcopy(empty);nz["tables"]["organizations"]=[{"id":1,"name":"Synthetic","country_code":"NZ"}]
        for name,snapshot in (("nz-2026:Test",nz),("de-2026:Disguised NZ",nz),("de-2026:Empty",empty),
                              ("de-2026:Multiple", {**empty,"tables":{**empty["tables"],"organizations":[{"id":1,"name":"A","country_code":"DE"},{"id":2,"name":"B","country_code":"DE"}]}}),
                              ("de-2026:Missing country",{**empty,"tables":{**empty["tables"],"organizations":[{"id":1,"name":"Synthetic"}]}})):
            with self.assertRaises(PermissionError):store.seed(ACCOUNT,name,"deny",snapshot)
            self.assertFalse(self.rest.rows);self.assertEqual(self.rest.txs,{})
        with self.assertRaises(ValueError):store.seed(ACCOUNT,"unqualified","deny",empty)
        with self.assertRaises(PermissionError):store.open(ACCOUNT,"nz-2026:Test")
        book=store.seed(ACCOUNT,"de-2026:Eligible","seed",{
            **empty,"tables":{**empty["tables"],"organizations":[{"id":1,"name":"Synthetic","country_code":"DE"}]}})["b"]
        self.assertEqual(self.rest.rows["books",book]["profile"],"de-2026")
        self.assertEqual(store.open(ACCOUNT,"de-2026:Eligible")["r"],1)
        for change in ([["organizations",1,"u",{"country_code":"NZ"}]],
                       [["organizations",1,"u",{"country_code":None}]],
                       [["organizations",2,"c",{"ord":2048,"name":"Synthetic","country_code":"NZ"}]],
                       [["organizations",2,"c",{"ord":2048,"name":"Synthetic","country_code":"DE"}]]):
            prior=deepcopy(self.rest.rows);n=len(self.rest.requests)
            with self.assertRaises(PermissionError):store.save(ACCOUNT,book,1,"deny",change)
            self.assertEqual(self.rest.rows,prior)
            self.assertTrue(all(m=="GET" for m,_,_ in self.rest.requests[n:]))
        self.assertEqual(store.save(ACCOUNT,book,1,"rename",[["organizations",1,"u",{"name":"New"}]])["r"],2)
        # Registry tampering cannot recast a key as an NZ book or another profile.
        prior=deepcopy(self.rest.rows);self.rest.rows["books",book]["profile"]="nz-2026"
        for action in (lambda:store.page(ACCOUNT,book,2,"organizations"),
                       lambda:store.save(ACCOUNT,book,2,"deny",[["organizations",1,"u",{"name":"No"}]])):
            with self.assertRaises(PermissionError):action()
        self.rest.rows["books",book]["profile"]="gb-2026"
        with self.assertRaises(ValueError):store.page(ACCOUNT,book,2,"organizations")
        self.rest.rows=prior
    def test_seed_canonical_double_only(self):
        # Semantically identical DOUBLE values are canonical, but exact
        # integer/int64 data must never be coerced or silently rounded.
        store=self.store()
        alias=deepcopy(self.snapshot)
        from schema import schema_for
        fields=schema_for(11,store.schema)
        for t,rows in alias["tables"].items():
            for row in rows:
                for k,v in row.items():
                    if fields[t][k]["type"]=="double":row[k]=float(v) if v else -0.0
        self.assertEqual(store.seed(ACCOUNT,"ru-2026:Romashka","seed",alias)["r"],1)
        self.assertEqual(self.seed()["r"],1)
        bad=deepcopy(self.snapshot);bad["tables"]["entries"][0]["amount"]=9007199254740993
        before=len(self.rest.requests)
        with self.assertRaises(ValueError):store.seed(ACCOUNT,"ru-2026:bad","seed",bad)
        self.assertEqual(len(self.rest.requests),before)
    def test_current_cloud_envelope_only(self):
        for root in ({"orion-version":"8"},{"orion-version":"9"},{"orion-version":"10"},
                     {"orion-version":"11","orion-history":"9,10,11"}):
            invalid=deepcopy(self.snapshot);invalid["root"]=root
            with self.assertRaises(ValueError):self.store().seed(ACCOUNT,"ru-2026:old","seed",invalid)
        invalid=deepcopy(self.snapshot);invalid["tables"].pop("supplier_originals")
        with self.assertRaises(ValueError):self.store().seed(ACCOUNT,"ru-2026:incomplete","seed",invalid)
        self.assertEqual(self.rest.requests,[])
        result=self.seed();b=result["b"]
        opened=self.store().open(ACCOUNT,"ru-2026:Romashka")
        self.assertEqual(opened["root"],{"orion-version":"11"})
        from schema import schema_for
        self.assertEqual(set(opened["tables"]),set(schema_for(11)))
        # A corrupt/non-current cloud root or omitted table cannot be reopened.
        head=next(v for (t,_),v in self.rest.rows.items() if t=="n_revisions")
        original=head["root"];meta=json.loads(original);meta["root"]={"orion-version":"10"}
        head["root"]=canonical(meta).decode()
        with self.assertRaises(ValueError):self.store().open(ACCOUNT,"ru-2026:Romashka")
        meta=json.loads(original);meta["counts"].pop("supplier_original_chunks")
        head["root"]=canonical(meta).decode()
        with self.assertRaises(ValueError):self.store().open(ACCOUNT,"ru-2026:Romashka")
        head["root"]=original
        self.assertEqual(self.store().open(ACCOUNT,"ru-2026:Romashka")["r"],1)
    def test_seed_compact_edit_and_reopen(self):
        first=self.seed()
        self.assertEqual(self.seed(),first)
        with self.assertRaises(Conflict):self.store().seed(ACCOUNT,"ru-2026:Romashka","wrong",self.snapshot)
        opened=self.store().open(ACCOUNT,"ru-2026:Romashka")
        self.assertEqual({t:[x["v"]for x in rows]for t,rows in opened["tables"].items()},self.snapshot["tables"])
        b=first["b"]
        before=len(self.rest.requests)
        result=self.store().save(ACCOUNT,b,1,"edit",[["counterparties",1,"u",{"name":"Private reviewed supplier"}]])
        self.assertEqual(result,{"b":b,"r":2})
        req=self.rest.requests[before:]
        print("compact edit body bytes",len(canonical({"b":b,"r":1,"t":"edit","p":[["counterparties",1,"u",{"name":"Private reviewed supplier"}]]})),
              "server calls",len(req),"server bodies",sum(len(canonical(x))for _,_,x in req if x is not None))
        stage=next(x for m,p,x in req if p.endswith("/operations"))
        self.assertEqual(len(stage["operations"]),2)
        typed=next(x for x in stage["operations"]if x["action"]=="update")
        self.assertEqual(typed["data"],{"name":"Private reviewed supplier"})
        after=self.store().open(ACCOUNT,"ru-2026:Romashka")
        self.assertEqual(after["tables"]["counterparties"][0]["v"]["name"],"Private reviewed supplier")
        self.assertEqual(after["tables"]["entries"],opened["tables"]["entries"])
    def test_atomic_disjoint_and_lost_ack(self):
        b=self.seed()["b"];self.rest.barrier=threading.Barrier(2)
        def run(n):
            try:return self.store().save(ACCOUNT,b,1,"edit"+str(n),[["counterparties",n,"u",{"name":"Winner "+str(n)}]])
            except Conflict:return "stale"
        with ThreadPoolExecutor(max_workers=2)as e:results=list(e.map(run,(1,2)))
        self.rest.barrier=None
        self.assertEqual(sum(r=="stale"for r in results),1)
        self.assertEqual(sum(isinstance(r,dict)for r in results),1)
        winner=1 if isinstance(results[0],dict)else 2
        opened=self.store().open(ACCOUNT,"ru-2026:Romashka")
        self.assertEqual(opened["r"],2)
        self.assertEqual(opened["tables"]["counterparties"][winner-1]["v"]["name"],"Winner "+str(winner))
        loser=3-winner
        self.assertEqual(opened["tables"]["counterparties"][loser-1]["v"]["name"],self.snapshot["tables"]["counterparties"][loser-1]["name"])
        self.rest.lost_commit=True
        saved=self.store().save(ACCOUNT,b,2,"lost",[["counterparties",3,"u",{"name":"Recovered"}]])
        self.assertEqual(saved["r"],3)
        self.assertEqual(self.store().save(ACCOUNT,b,2,"lost",[["counterparties",3,"u",{"name":"Recovered"}]]),saved)
        with self.assertRaises(Conflict):self.store().save(ACCOUNT,b,2,"lost",[["counterparties",3,"u",{"name":"Forged"}]])
    def test_partial_stage_and_audit_guards(self):
        b=self.seed()["b"];self.rest.partial_stage=True
        with self.assertRaises(Unresolved):self.store().save(ACCOUNT,b,1,"partial",[["counterparties",1,"u",{"name":"Fail"}]])
        self.assertEqual(self.store().open(ACCOUNT,"ru-2026:Romashka")["r"],1)
        self.assertEqual(self.store().save(ACCOUNT,b,1,"partial",[["counterparties",1,"u",{"name":"Retry"}]])["r"],2)
        for patch in (
            [["documents",1,"u",{"comment":"Rewrite posted"}]],
            [["entries",1,"u",{"amount":100.0}]],
            [["stock_operations",1,"c",{"ord":1024,"quantity_milli":1000}]],
            [["counterparties",1,"d",{}]],
        ):
            with self.assertRaises((ValueError,Conflict)):self.store().save(ACCOUNT,b,2,"malicious",patch)
        self.assertEqual(self.store().open(ACCOUNT,"ru-2026:Romashka")["r"],2)
    def test_compact_create_defaults_and_present_empty(self):
        b=self.seed()["b"];store=self.store()
        from schema import schema_for
        fields=schema_for(11,store.schema)["items"]
        names=sorted(k for k in fields if k!="id")
        zeros=[names.index("price")+1,names.index("sku")+1]
        p=[["items",999,"c",{"ord":999*1024,"name":"Review item"},zeros]]
        before=len(self.rest.requests)
        with self.assertRaises(ValueError):store.save(ACCOUNT,b,1,"bad-schema",p,h="wrong")
        self.assertEqual(len(self.rest.requests),before)
        invalid=deepcopy(p);invalid[0][3]["price"]=1.0
        with self.assertRaises(ValueError):store.save(ACCOUNT,b,1,"duplicate",invalid,h=store.schema_hash)
        self.assertEqual(store.save(ACCOUNT,b,1,"new-item",p,h=store.schema_hash)["r"],2)
        reopened=store.open(ACCOUNT,"ru-2026:Romashka")
        row=next(x["v"]for x in reopened["tables"]["items"]if x["v"]["id"]==999)
        self.assertEqual(row,{"id":999,"name":"Review item","price":0,"sku":""})
        self.assertNotIn("unit_id",row)
        # Native-version field projection is not allowed, even though physical
        # storage is the full typed superset.
        target=next(r for (t,_),r in self.rest.rows.items()if t=="n_documents")
        target["unqualified_future_field"]="unqualified-newer-evidence"
        with self.assertRaises(ValueError):store.open(ACCOUNT,"ru-2026:Romashka")

    def test_existing_draft_complete_capture(self):
        # Actual existing Romashka draft #10 has two source lines. These are
        # deliberately structural test amounts, not native tax qualification.
        b=self.seed()["b"];store=self.store()
        lines=[r for r in self.snapshot["tables"]["doc_lines"] if r["document_id"]==10]
        self.assertEqual(len(lines),2)
        patch=[];exact=[]
        for row in lines:
            amounts={"amount_minor":10000,"vat_minor":2000,"total_minor":12000}
            patch.append(["doc_lines",row["id"],"u",amounts])
            exact.append({**row,**amounts})
        self.assertEqual(store.save(ACCOUNT,b,1,"save-draft",patch)["r"],2)
        doc=next(r for r in self.snapshot["tables"]["documents"] if r["id"]==10)
        values={"posted":True,"exact_money":True,"amount_minor":20000,"vat_minor":4000,"total_minor":24000}
        header={k:doc[k] for k in ("doc_type_id","date","number")}
        journal={"amount_minor":24000,"debit_id":1,"credit_id":2,"exact_money":True,"date":doc["date"]}
        post=[["documents",10,"u",values],
              ["posting_revisions",999,"c",{"ord":999*1024,"document_id":10,
                "action":"post","lines_captured":True,**header,**{k:v for k,v in values.items() if k!="posted"}}],
              ["entries",999,"c",{"ord":999*1024,"document_id":10,**journal}],
              ["revision_entries",999,"c",{"ord":999*1024,"revision_id":999,**journal}]]
        for k,row in enumerate(exact,999):
            post.append(["revision_lines",k,"c",{"ord":k*1024,"revision_id":999,"source_line_id":row["id"],
                **{x:v for x,v in row.items() if x not in ("id","document_id")}}])
        self.assertFalse(any(c[0]=="doc_lines" for c in post))
        # Matching GL and revision rows alone cannot establish that the
        # journal agrees with the invoice's gross amount and booking date.
        for change in ({"amount_minor":23999},{"date":"2030-01-01"},{"debit_id":2}):
            bad=deepcopy(post)
            for table,_,_,values in bad:
                if table in ("entries","revision_entries"):values.update(change)
            with self.assertRaisesRegex(ValueError,"Journal does not reconcile"):
                store.save(ACCOUNT,b,2,"bad-journal",bad)
        # Offsetting errors preserve every header sum and both captures.
        bad=deepcopy(post)
        for i,row in enumerate(exact):
            changed=row["total_minor"]+(-1 if i else 1)
            bad.append(["doc_lines",row["id"],"u",{"total_minor":changed}])
            bad[4+i][3]["total_minor"]=changed
        with self.assertRaisesRegex(ValueError,"Inconsistent exact invoice line"):
            store.save(ACCOUNT,b,2,"bad-lines",bad)
        # Omitting untouched source line fails, regardless of balanced header.
        for bad in (post[:-1],deepcopy(post)):
            if len(bad)==len(post):bad[-1][3]["amount_minor"]+=1
            before=len(self.rest.requests)
            with self.assertRaises(ValueError):store.save(ACCOUNT,b,2,"bad-post",bad)
            self.assertFalse(any(m=="POST" for m,_,_ in self.rest.requests[before:]))
        self.assertEqual(store.save(ACCOUNT,b,2,"ordinary-post",post)["r"],3)
        reopened=store.open(ACCOUNT,"ru-2026:Romashka")
        self.assertEqual([r["v"]for r in reopened["tables"]["doc_lines"]if r["v"]["document_id"]==10],exact)
        self.assertTrue(next(r["v"] for r in reopened["tables"]["documents"] if r["v"]["id"]==10)["posted"])
        with self.assertRaises(ValueError):store.save(ACCOUNT,b,3,"rewrite",[["doc_lines",lines[0]["id"],"u",{"amount_minor":1}]])
    def _draft_case(self,profile="gb-2026",mutate=None):
        # Literal small independently checked amounts, not a purported bank
        # or legal invoice: 22.56+4.51=27.07 and 10.01+2.00=12.01.
        from schema import schema_for
        self.rest=FakeREST()
        self.snapshot={"root":{"orion-version":"11"},"tables":{t:[] for t in schema_for(11)}}
        self.snapshot["tables"]["organizations"]=[{"id":1,"country_code":profile[:2].upper(),"name":"QA only"}]
        def amounts(net,tax):
            return {"amount_minor":net,"vat_minor":tax,"total_minor":net+tax,
                    "amount":net/100,"vat":tax/100,"total":(net+tax)/100}
        self.snapshot["tables"]["items"]=[{"id":1,"kind":"service","name":"QA service"}]
        docs=[{"id":1,"supply_kind":"services","tax_scheme":"ordinary","doc_type_id":2,"date":"2027-01-02","number":"QA-DRAFT","exact_money":True,"posted":False,**amounts(3257,651)},
              {"id":2,"supply_kind":"services","tax_scheme":"ordinary","doc_type_id":2,"date":"2027-01-01","number":"QA-POSTED","exact_money":True,"posted":True,**amounts(1000,200)}]
        lines=[{"id":1,"item_id":1,"document_id":1,**amounts(2256,451)},{"id":2,"item_id":1,"document_id":1,**amounts(1001,200)},
               {"id":3,"item_id":1,"document_id":2,**amounts(1000,200)}]
        self.snapshot["tables"]["documents"]=docs
        self.snapshot["tables"]["doc_lines"]=lines
        self.snapshot["tables"]["entries"]=[{"id":1,"document_id":2,"debit_id":1,"credit_id":2,"amount_minor":1200,"exact_money":True}]
        self.snapshot["tables"]["posting_revisions"]=[{"id":1,"document_id":2,"action":"post","date":"2027-01-01","exact_money":True}]
        self.snapshot["tables"]["revision_lines"]=[{"id":1,"revision_id":1,"source_line_id":3,**amounts(1000,200)}]
        # An unrelated approved snapshot actor retains posting evidence.
        if mutate:mutate(self.snapshot["tables"])
        from schema import native_double
        fields=schema_for(11)
        for t,rows in self.snapshot["tables"].items():
            for row in rows:
                for k,v in row.items():
                    if fields[t][k]["type"]=="double":row[k]=native_double(v)
        name=profile+":Synthetic draft proof"
        store=self.store();b=store.seed(ACCOUNT,name,"draft-seed",self.snapshot)["b"]
        return store,b,name,amounts

    def test_delete_staging_wire_omits_data(self):
        # Independently reproduce real provider shape: a bad stage has zero
        # operations, rolls back, and leaves committed rows untouched. A
        # valid delete stages without a data member, never as an empty map.
        db=Tables(self.rest,"ledger-normalized-test")
        db.create("n_documents","test-draft",{"book_key":"test","seed_key":"test","id":1,"ord":1024})
        db.create("n_documents","keep-draft",{"book_key":"test","seed_key":"test","id":2,"ord":2048})
        before=deepcopy(self.rest.rows)
        tx=self.rest("POST","/tablesdb/transactions",{})["$id"]
        path="/tablesdb/transactions/"+tx
        delete={"action":"delete","databaseId":"ledger-normalized-test","tableId":"n_documents","rowId":"test-draft"}
        with self.assertRaises(HTTPFailure) as bad:
            self.rest("POST",path+"/operations",{"operations":[{**delete,"data":{}}]})
        self.assertEqual(bad.exception.status,400)
        self.assertEqual(self.rest("GET",path,None)["operations"],0)
        self.assertEqual(self.rest("PATCH",path,{"rollback":True})["status"],"rolled_back")
        self.assertEqual(self.rest.rows,before)
        db.atomic([("delete","n_documents","test-draft",{}),("update","n_documents","keep-draft",{"number":"QA-UPDATED"}),("create","n_documents","new-draft",{"book_key":"test","seed_key":"test","id":3,"ord":3072})])
        stage=next(body["operations"] for _,url,body in reversed(self.rest.requests) if url.endswith("/operations"))
        self.assertEqual(stage[0],delete)
        self.assertEqual(stage[1]["data"],{"number":"QA-UPDATED"})
        self.assertEqual(stage[2]["data"],{"book_key":"test","seed_key":"test","id":3,"ord":3072,"$permissions":[]})
        self.assertNotIn(("n_documents","test-draft"),self.rest.rows)
        self.assertEqual(self.rest.rows["n_documents","keep-draft"]["number"],"QA-UPDATED")
        self.assertEqual(self.rest.rows["n_documents","new-draft"]["$permissions"],[])

    def test_exact_draft_delete_and_replay(self):
        for profile in ("de-2026","gb-2026","ie-2026","mt-2026"):
            with self.subTest(profile=profile):
                store,b,name,amounts=self._draft_case(profile)
                before=store.open(ACCOUNT,name)
                self.rest.lost_commit=True
                line_patch=[["doc_lines",2,"d",{}],["documents",1,"u",amounts(2256,451)]]
                start=len(self.rest.requests)
                reply=store.save(ACCOUNT,b,1,"line-delete",line_patch)
                req=self.rest.requests[start:]
                operations=next(x["operations"]for m,u,x in req if u.endswith("/operations"))
                self.assertEqual(len(operations),3)
                self.assertEqual([x["action"] for x in operations],["delete","update","create"])
                self.assertEqual(set(operations[0]),{"action","databaseId","tableId","rowId"})
                self.assertEqual(operations[1]["data"]["total_minor"],2707)
                self.assertEqual(operations[2]["data"]["$permissions"],[])
                print("Draft line delete",profile,"native RPC 1; provider calls",len(req),"reads",sum(m=="GET" for m,_,_ in req))
                self.assertEqual(reply["r"],2)
                self.assertEqual(self.store().save(ACCOUNT,b,1,"line-delete",line_patch),reply)
                after=self.store().open(ACCOUNT,name)
                self.assertEqual([x["v"]["id"]for x in after["tables"]["doc_lines"]],[1,3])
                self.assertEqual(after["tables"]["documents"][0]["v"]["total_minor"],2707)
                for t in ("posting_revisions","revision_lines","entries"):
                    self.assertEqual(before["tables"][t],after["tables"][t])
                # Survivors retain exact ordinals.
                self.assertEqual(after["tables"]["doc_lines"],[before["tables"]["doc_lines"][0],before["tables"]["doc_lines"][2]])
                full=[["doc_lines",1,"d",{}],["documents",1,"d",{}]]
                self.rest.partial_stage=True
                with self.assertRaises(Unresolved):store.save(ACCOUNT,b,2,"draft-delete",full)
                self.assertEqual(store.open(ACCOUNT,name),after)
                start=len(self.rest.requests)
                self.assertEqual(store.save(ACCOUNT,b,2,"draft-delete",full)["r"],3)
                whole=next(x["operations"] for _,u,x in self.rest.requests[start:] if u.endswith("/operations"))
                self.assertEqual([op["action"] for op in whole],["delete","delete","create"])
                self.assertTrue(all(set(op)=={"action","databaseId","tableId","rowId"} for op in whole[:2]))
                self.assertEqual(whole[2]["data"]["$permissions"],[])
                reopened=store.open(ACCOUNT,name)
                self.assertEqual(reopened["tables"]["documents"],[before["tables"]["documents"][1]])
                self.assertEqual(reopened["tables"]["doc_lines"],[before["tables"]["doc_lines"][2]])
                # ID/ordinal reuse of wholly removed, never-posted draft is
                # scoped to a new revision. Old exact receipt may acknowledge,
                # never repeat the mutation against the reused identity.
                new_doc={"ord":1024,"supply_kind":"services","tax_scheme":"ordinary","doc_type_id":2,"date":"2027-02-01","number":"QA-NEW","exact_money":True,**amounts(2000,400)}
                new_line={"ord":1024,"item_id":1,"document_id":1,**amounts(2000,400)}
                self.assertEqual(store.save(ACCOUNT,b,3,"new-id",[["documents",1,"c",new_doc],["doc_lines",1,"c",new_line]])["r"],4)
                same=store.open(ACCOUNT,name)
                self.assertEqual(store.save(ACCOUNT,b,2,"draft-delete",full)["r"],3)
                with self.assertRaises(Conflict):store.save(ACCOUNT,b,2,"stale-delete",full)
                self.assertEqual(store.open(ACCOUNT,name),same)
                receipts=[json.loads(r["delta"]) for (t,_),r in self.rest.rows.items() if t=="n_revisions" and r["revision"] in (3,4)]
                self.assertTrue(any(x["rows"][1][2]=="d" and x["rows"][1][3]["before"]["number"]=="QA-DRAFT" for x in receipts))
                self.assertTrue(any(x["rows"][0][2]=="c" and x["rows"][0][3]["after"]["number"]=="QA-NEW" for x in receipts))

    def test_exact_draft_delete_refusals(self):
        for mutate in (
            lambda t:t["documents"][0].update(posted=True),
            lambda t:t["documents"][0].update(exact_money=False),
            lambda t:t["documents"][0].update(doc_type_id=5),
            lambda t:t["documents"][0].update(supply_kind="goods"),
            lambda t:t["documents"][0].update(supply_kind="gb_once_sent"),
            lambda t:t["documents"][0].update(payment_reference="payment-evidence"),
            lambda t:t["documents"][0].update(shipment_reference="shipment-evidence"),
            lambda t:t["documents"][0].update(tax_scheme="advance"),
            lambda t:t["items"][0].update(kind="goods"),
            lambda t:t["documents"][0].update(import_source="foreign"),
            lambda t:t["documents"][0].update(currency_id=2),
            lambda t:t["documents"][0].update(correction_of=2),
            lambda t:t["documents"][1].update(correction_of=1),
            lambda t:t["posting_revisions"].append({"id":2,"document_id":1,"action":"post"}),
            lambda t:t["revision_lines"].append({"id":2,"revision_id":1,"source_line_id":2}),
            lambda t:t["entries"].append({"id":2,"document_id":1}),
            lambda t:t["entries"][0].update(source_line=2),
            lambda t:t["import_attachments"].append({"id":1,"guid":"QA"}),
            lambda t:t["issued_originals"].append({"id":1,"document_id":1}),
            lambda t:t["supplier_originals"].append({"id":1,"document_id":1}),
            lambda t:t["bank_allocations"].append({"id":1,"invoice_id":1}),
            lambda t:t["stock_operations"].append({"id":1,"document_id":1}),
            lambda t:t["asset_lines"].append({"id":1,"document_id":1}),
            lambda t:t["payroll_lines"].append({"id":1,"document_id":1}),
            lambda t:t["import_sources"].append({"id":1,"record_id":1,"table_name":"documents"}),
            lambda t:(t["period_locks"].append({"id":1,"closed_through":"2027-01-02"}),
                      t["period_closures"].append({"id":1,"closed_through":"2027-01-02",
                                                   "recorded_utc":"2027-01-03T01:02:03Z"})),
            lambda t:t["doc_lines"][0].update(is_traceable=True),
        ):
            store,b,name,amounts=self._draft_case(mutate=mutate)
            before=store.open(ACCOUNT,name);start=len(self.rest.requests)
            with self.assertRaises(ValueError):store.save(ACCOUNT,b,1,"bad-line",[["doc_lines",2,"d",{}],["documents",1,"u",amounts(2256,451)]])
            self.assertFalse(any(m=="POST" for m,_,_ in self.rest.requests[start:]))
            self.assertEqual(store.open(ACCOUNT,name),before)
        store,b,name,amounts=self._draft_case()
        before=store.open(ACCOUNT,name)
        for p in ([["documents",1,"d",{}]], [["doc_lines",2,"d",{}]],
                  [["doc_lines",2,"d",{"amount_minor":1001}]],
                  [["doc_lines",2,"d",{}],["documents",1,"u",amounts(2256,450)]],
                  [["doc_lines",2,"d",{}],["documents",1,"u",{"date":"2027-01-03",**amounts(2256,451)}]],
                  [["doc_lines",2,"d",{}],["doc_lines",2,"d",{}]],
                  [["doc_lines",3,"d",{}]], [["documents",2,"d",{}]],
                  [["posting_revisions",1,"d",{}]], [["entries",1,"d",{}]],
                  [["organizations",1,"d",{}]],
                  [["doc_lines",2,"d",{}],["documents",1,"u",amounts(2256,451)],["organizations",1,"u",{"name":"unrelated edit"}]]):
            start=len(self.rest.requests)
            with self.assertRaises(ValueError):store.save(ACCOUNT,b,1,"bad",p)
            self.assertFalse(any(m=="POST" for m,_,_ in self.rest.requests[start:]))
            self.assertEqual(store.open(ACCOUNT,name),before)

    def test_fresh_contract_advance_gate_and_indexed_reference_size(self):
        # Current authored cloud samples have no qualified advance-reference
        # operations. Even an approved synthetic seed that asserts one fails
        # before creating any registry/staging records.
        with self.assertRaisesRegex(ValueError,"Advance invoice references"):
            self._draft_case(mutate=lambda t:t["documents"][1].update(advance_invoice_refs="QA-DRAFT"))
        self.assertEqual(self.rest.rows,{})
        store,b,name,amounts=self._draft_case()
        start=len(self.rest.requests)
        with self.assertRaises(ValueError):store.save(ACCOUNT,b,1,"advance-ref-edit",[["documents",1,"u",{"advance_invoice_refs":"QA-ADV"}]])
        self.assertFalse(any(m=="POST" for m,_,_ in self.rest.requests[start:]))
        # Explicit old-fresh contract refusal, not a compatibility migration.
        head=next(r for (t,_),r in self.rest.rows.items() if t=="n_revisions")
        pinned=json.loads(head["root"]);self.assertEqual(pinned["contract_schema"],store.schema_hash)
        for old in ({k:v for k,v in pinned.items() if k!="contract_schema"},{**pinned,"contract_schema":"0"*64}):
            head["root"]=canonical(old).decode()
            with self.assertRaisesRegex(ValueError,"fresh-schema"):store.open(ACCOUNT,name)
            with self.assertRaisesRegex(ValueError,"fresh-schema"):store.save(ACCOUNT,b,1,"old-head",[["documents",1,"u",{"comment":"blocked"}]])
        head["root"]=canonical(pinned).decode()
        # Query-only scale witness, not a second fabricated large financial
        # dataset: the unseen unrelated rows are represented by their logical
        # committed counts; every actual provider list in a reference table
        # must include target IDs. No unscoped/fallback listing is allowed.
        enlarged=deepcopy(pinned)
        for table in ("documents","entries","revision_lines"):enlarged["counts"][table]=1001
        head["root"]=canonical(enlarged).decode()
        start=len(self.rest.requests)
        self.assertEqual(store.save(ACCOUNT,b,1,"target-ids-only",[["doc_lines",2,"d",{}],["documents",1,"u",amounts(2256,451)]])["r"],2)
        reference_keys={"n_documents":{"correction_of"},"n_entries":{"document_id","source_line"},"n_revision_lines":{"source_line_id"}}
        observed=set()
        for method,url,_ in self.rest.requests[start:]:
            p=urlparse(url);table=p.path.split("/")[4] if p.path.startswith("/tablesdb/ledger-normalized-test/tables/") else ""
            if method!="GET" or table not in reference_keys or not p.query:continue
            query=[json.loads(i)for i in parse_qs(p.query)["queries[]"]]
            exact=[q for q in query if q.get("attribute") in reference_keys[table] and q["method"]=="equal"]
            self.assertEqual(len(exact),1,(table,query));self.assertIn(exact[0]["values"],([1],[2]))
            self.assertIn({"method":"limit","values":[1]},query)
            observed.add((table,exact[0]["attribute"]))
        self.assertEqual(observed,{(table,k)for table,keys in reference_keys.items()for k in keys})
        receipt=next(r for (t,_),r in self.rest.rows.items() if t=="n_revisions" and r["revision"]==2)
        self.assertEqual(json.loads(receipt["root"])["counts"]["entries"],1001)

    def test_fresh_contract_pin_is_server_written(self):
        # Caller cannot introduce a physical schema field in native XML/root.
        original=deepcopy(self.snapshot)
        self.snapshot["root"]["contract_schema"]="0"*64
        with self.assertRaises(ValueError):self.seed()
        self.assertEqual(self.rest.rows,{})
        self.snapshot=original
        self.snapshot["tables"]["documents"][0]["contract_schema"]="0"*64
        with self.assertRaises(ValueError):self.seed()
        self.assertEqual(self.rest.rows,{})
        self.snapshot=original=sample()
        start=self.store();source=deepcopy(self.snapshot)
        # Simulate an interrupted seed from the previous unpinned contract.
        # Registry rows are server-owned; no financial rows have been staged.
        start.identity.register(ACCOUNT)
        name="ru-2026:Romashka"
        book=start.identity.create_book(ACCOUNT,name)
        _,actor,_=start._book(ACCOUNT,book)
        from store import rid
        old_hash=digest(["seed-v5",actor,source])
        old_intent={"book_key":book,"seed_key":digest([book,"seed",old_hash]),
                    "token_hash":digest("seed"),"request_hash":old_hash,"actor_generation":actor}
        start.db.create("n_seed_intents",rid(["seed-intent",book]),old_intent)
        before=deepcopy(self.rest.rows)
        with self.assertRaises(Conflict):start.seed(ACCOUNT,name,"seed",source)
        self.assertEqual(self.rest.rows,before)

    def test_exact_draft_delete_race(self):
        store,b,name,amounts=self._draft_case()
        line=[["doc_lines",2,"d",{}],["documents",1,"u",amounts(2256,451)]]
        edit=[["documents",1,"u",{"comment":"Concurrent editor"}]]
        before=store.open(ACCOUNT,name);self.rest.barrier=threading.Barrier(2)
        def run(x):
            try:return self.store().save(ACCOUNT,b,1,x[0],x[1])
            except Conflict:return "stale"
        with ThreadPoolExecutor(max_workers=2)as pool:out=list(pool.map(run,(("delete",line),("edit",edit))))
        self.rest.barrier=None
        self.assertEqual(sum(r=="stale"for r in out),1)
        now=store.open(ACCOUNT,name)
        self.assertEqual(now["r"],2)
        if out[0]=="stale":
            self.assertEqual(now["tables"]["doc_lines"],before["tables"]["doc_lines"])
            self.assertEqual(now["tables"]["documents"][0]["v"]["comment"],"Concurrent editor")
        else:
            self.assertEqual(now["tables"]["documents"][0]["v"]["total_minor"],2707)
            self.assertFalse(any(r["v"]["id"]==2 for r in now["tables"]["doc_lines"]))

    def test_paged_exact_open_and_torn_read(self):
        self.seed()
        opened=self.store(10).open(ACCOUNT,"ru-2026:Romashka")
        self.assertIn("counts",opened);self.assertNotIn("tables",opened)
        b,r=opened["b"],opened["r"]
        reconstructed={}
        for t,count in opened["counts"].items():
            rows=[];cursor=None
            while len(rows)<count:
                result=self.store(10).page(ACCOUNT,b,r,t,cursor)["rows"]
                self.assertTrue(result);rows+=result;cursor=result[-1]["v"]["id"]
            self.assertEqual(len(rows),count)
            reconstructed[t]=[item["v"]for item in rows]
        self.assertEqual(reconstructed,self.snapshot["tables"])
        first=self.store(10).page(ACCOUNT,b,r,"documents")["rows"]
        self.assertEqual(len(first),8)
        self.store().save(ACCOUNT,b,r,"interleaved",[["counterparties",1,"u",{"name":"Later"}]])
        with self.assertRaises(Conflict):
            self.store(10).page(ACCOUNT,b,r,"documents",first[-1]["v"]["id"])
        # Explicit reopen starts at the newer immutable fence.
        self.assertEqual(self.store(10).open(ACCOUNT,"ru-2026:Romashka")["r"],2)
        with self.assertRaises(ValueError):self.store(10).page(ACCOUNT,b,2,"documents",999999)

    def test_function_auth_and_compact_envelope(self):
        import main as function
        class Req:
            headers={"x-appwrite-user-jwt":"session","x-appwrite-key":"dynamic","x-appwrite-user-id":"forged"}
            body_text=json.dumps({"o":"seed","name":"ru-2026:Romashka","t":"seed","snapshot":self.snapshot})
        class Res:
            @staticmethod
            def json(body,status,headers):return body,status,headers
        class Context:req=Req();res=Res()
        with patch.dict("os.environ",{},clear=True):
            self.assertEqual(function.main(Context())[1],503)
        auth=[];fail=None
        def fake_transport(endpoint,project,headers,deadline):
            auth.append(headers)
            if "X-Appwrite-JWT" in headers:
                def account(method,path,body):
                    if fail is not None:raise HTTPFailure(fail)
                    return ACCOUNT
                return account
            return self.rest
        env={"LEDGER_V5_PREVIEW_ENABLED":"isolated-qualification-only",
             "APPWRITE_FUNCTION_API_ENDPOINT":"https://test.cloud.appwrite.io/v1",
             "APPWRITE_FUNCTION_PROJECT_ID":"synthetic","LEDGER_V5_ISOLATED_DATABASE":"ledger-normalized-test",
             "LEDGER_V5_REVIEWED_SEED_SHA":digest(self.snapshot)}
        with patch.dict("os.environ",env,clear=True),patch.object(function,"transport",fake_transport):
            result,status,_=function.main(Context());self.assertEqual(status,200)
            b=result["result"]["b"]
            Context.req.body_text=json.dumps({"o":"save","b":b,"r":1,"t":"name","p":[["counterparties",1,"u",{"name":"Private edit"}]]})
            self.assertEqual(function.main(Context())[1],200)
            for code,expected in ((401,401),(403,401),(429,503),(503,503)):
                auth.clear();fail=code
                self.assertEqual(function.main(Context())[1],expected)
                self.assertEqual(auth,[{"X-Appwrite-JWT":"session"}])
            fail=None
            Context.req.body_text=json.dumps({"o":"open","name":"ru-2026:Romashka","owner":"forged"})
            self.assertEqual(function.main(Context())[1],400)

    def test_owner_internal_gate_exact_environment_and_verified_allowlist(self):
        import main as function
        class Req:
            headers={"x-appwrite-user-jwt":"session","x-appwrite-key":"dynamic","x-appwrite-user-id":ACCOUNT["$id"]}
            body_text=json.dumps({"o":"open","name":"ru-2026:Missing QA book"})
        class Res:
            @staticmethod
            def json(body,status,headers):return body,status,headers
        class Context:req=Req();res=Res()
        env={"LEDGER_V5_OWNER_QA_ENABLED":"owner-internal-qa-only",
             "APPWRITE_FUNCTION_API_ENDPOINT":function.OWNER_QA_ENDPOINT,
             "APPWRITE_FUNCTION_PROJECT_ID":function.OWNER_QA_PROJECT,
             "LEDGER_V5_OWNER_QA_DATABASE":function.OWNER_QA_DATABASE,
             "LEDGER_V5_OWNER_QA_USERS":ACCOUNT["$id"],
             "LEDGER_V5_REVIEWED_SEED_SHA":digest(self.snapshot)}
        calls=[];provider_paths=[];verified=ACCOUNT
        def fake_transport(endpoint,project,headers,deadline):
            calls.append((endpoint,project,headers))
            self.assertEqual((endpoint,project),(function.OWNER_QA_ENDPOINT,function.OWNER_QA_PROJECT))
            if "X-Appwrite-JWT" in headers:
                self.assertEqual(headers,{"X-Appwrite-JWT":"session"})
                return lambda method,path,body:verified
            self.assertEqual(headers,{"X-Appwrite-Key":"dynamic"})
            def request(method,path,body):
                provider_paths.append(path)
                if "/tables/" in path:
                    self.assertTrue(path.startswith("/tablesdb/"+function.OWNER_QA_DATABASE+"/tables/"))
                    path=path.replace("/tablesdb/"+function.OWNER_QA_DATABASE+"/","/tablesdb/ledger-normalized-test/",1)
                return self.rest(method,path,body)
            return request
        cases=[
            {},
            {**env,"LEDGER_V5_OWNER_QA_ENABLED":"enabled"},
            {**env,"APPWRITE_FUNCTION_API_ENDPOINT":"https://other.cloud.appwrite.io/v1"},
            {**env,"APPWRITE_FUNCTION_PROJECT_ID":"wrong-project"},
            {**env,"LEDGER_V5_OWNER_QA_DATABASE":"ledger-normalized-test"},
            {**env,"LEDGER_V5_OWNER_QA_USERS":""},
            {**env,"LEDGER_V5_OWNER_QA_USERS":ACCOUNT["$id"]+","+ACCOUNT["$id"]},
            {**env,"LEDGER_V5_OWNER_QA_USERS":"owner$wildcard"},
            {**env,"LEDGER_V5_OWNER_QA_DEMO_USERS":"unapproved-demo"},
            {**env,"LEDGER_V5_OWNER_QA_DEMO_USERS":ACCOUNT["$id"]+","+ACCOUNT["$id"]},
            {**env,"LEDGER_V5_PREVIEW_ENABLED":"isolated-qualification-only"},
            {**env,"LEDGER_V5_ISOLATED_DATABASE":"ledger-normalized-test"},
            {"LEDGER_V5_PREVIEW_ENABLED":"isolated-qualification-only",
             "APPWRITE_FUNCTION_API_ENDPOINT":function.OWNER_QA_ENDPOINT,
             "APPWRITE_FUNCTION_PROJECT_ID":function.OWNER_QA_PROJECT,
             "LEDGER_V5_ISOLATED_DATABASE":"ledger-normalized-test"},
            {"LEDGER_V5_PREVIEW_ENABLED":"isolated-qualification-only",
             "APPWRITE_FUNCTION_API_ENDPOINT":"https://test.cloud.appwrite.io/v1",
             "APPWRITE_FUNCTION_PROJECT_ID":"isolated-test",
             "LEDGER_V5_ISOLATED_DATABASE":function.OWNER_QA_DATABASE},
        ]
        for invalid in cases:
            with self.subTest(env=invalid),patch.dict("os.environ",invalid,clear=True),patch.object(function,"transport",fake_transport):
                calls.clear()
                self.assertEqual(function.main(Context())[1],503)
                self.assertEqual(calls,[])
        with patch.dict("os.environ",env,clear=True),patch.object(function,"transport",fake_transport):
            calls.clear();Context.req.headers={"x-appwrite-key":"dynamic"}
            self.assertEqual(function.main(Context())[1],401);self.assertEqual(calls,[])
            Context.req.headers=Req.headers={"x-appwrite-user-jwt":"session","x-appwrite-key":"dynamic","x-appwrite-user-id":ACCOUNT["$id"]}
            for account,status in (({**ACCOUNT,"email":""},401),({**ACCOUNT,"$id":"unapproved-owner"},403)):
                verified=account;calls.clear()
                self.assertEqual(function.main(Context())[1],status)
                self.assertEqual([x[2]for x in calls],[{"X-Appwrite-JWT":"session"}])
                self.assertEqual(provider_paths,[])
            verified=ACCOUNT;calls.clear()
            Context.req.body_text=json.dumps({"o":"open","name":"ru-2026:Missing QA book","owner":"unapproved-owner"})
            self.assertEqual(function.main(Context())[1],400);self.assertEqual(provider_paths,[])
            Context.req.body_text=json.dumps({"o":"open","name":"ru-2026:Missing QA book"})
            self.assertEqual(function.main(Context())[1],404)
            self.assertTrue(provider_paths);self.assertFalse(self.rest.rows)
            provider_paths.clear()
            Context.req.body_text=json.dumps({"o":"seed","name":"nz-2026:Direct RPC","t":"qa-seed","snapshot":self.snapshot})
            self.assertEqual(function.main(Context())[:2],({"error":"storage_authorization_unverified"},403))
            self.assertEqual(provider_paths,[]);self.assertFalse(self.rest.rows)
            Context.req.body_text=json.dumps({"o":"seed","name":"ru-2026:Reviewed synthetic book","t":"qa-seed","snapshot":self.snapshot})
            result,status,_=function.main(Context());self.assertEqual(status,200)
            self.assertEqual(result["result"]["r"],1)
            self.assertTrue(self.rest.rows)
    def test_private_editable_demo_scope_expiry_rate_and_limits(self):
        import main as function
        import store as storage
        from registry import DEMO_BOOK_NAME
        now=time.time();clock=[now]
        def ts(n):return datetime.datetime.fromtimestamp(n,datetime.timezone.utc).isoformat()
        guest={"$id":"guest-a","$createdAt":ts(now-30),"status":True,"email":""}
        other={**guest,"$id":"guest-b"}
        ordinary={**guest,"$id":"ordinary","email":"ordinary@example.invalid"}
        verified=[guest];calls=[];provider=[]
        self.rest.row_created_at=ts(now-10)
        class Req:
            headers={"x-appwrite-user-jwt":"session","x-appwrite-key":"dynamic","x-appwrite-user-id":"forged"}
            body_text=""
        class Res:
            @staticmethod
            def json(body,status,headers):return body,status,headers
        class Context:req=Req();res=Res()
        def fake_transport(endpoint,project,headers,deadline):
            calls.append(headers.copy())
            if "X-Appwrite-JWT" in headers:return lambda m,p,b:verified[0]
            def request(method,path,body):
                provider.append((method,path,deepcopy(body)))
                path=path.replace("/tablesdb/"+function.OWNER_QA_DATABASE+"/","/tablesdb/ledger-normalized-test/",1)
                return self.rest(method,path,body)
            return request
        env={"LEDGER_V5_OWNER_QA_ENABLED":"owner-internal-qa-only",
             "APPWRITE_FUNCTION_API_ENDPOINT":function.OWNER_QA_ENDPOINT,
             "APPWRITE_FUNCTION_PROJECT_ID":function.OWNER_QA_PROJECT,
             "LEDGER_V5_OWNER_QA_DATABASE":function.OWNER_QA_DATABASE,
             "LEDGER_V5_OWNER_QA_USERS":"guest-a,guest-b,ordinary",
             "LEDGER_V5_OWNER_QA_DEMO_USERS":"guest-a,guest-b",
             "LEDGER_V5_REVIEWED_EXAMPLE_CONFIG":"ru-2026",
             "LEDGER_V5_REVIEWED_SEED_SHA":digest(self.snapshot)}
        def rpc(body,expected):
            Context.req.body_text=json.dumps(body)
            reply,code,_=function.main(Context());self.assertEqual(code,expected,reply)
            return reply.get("result")
        with tempfile.TemporaryDirectory() as work:
            package=Path(work);(package/"reviewed-example.json").write_bytes(canonical(self.snapshot))
            with patch.dict("os.environ",env,clear=True),patch.object(function,"transport",fake_transport),patch.object(function,"__file__",str(package/"main.py")),patch.object(storage.time,"time",lambda:clock[0]):
                rpc({"o":"seed","name":"arbitrary","t":"fake","snapshot":self.snapshot},403)
                rpc({"o":"open","name":"arbitrary"},403)
                self.assertEqual(provider,[])
                opened=rpc({"o":"demo_open","config":"ru-2026"},200)
                b=opened["b"];self.assertEqual(opened["r"],1)
                self.assertEqual(set(opened["tables"]),set(self.snapshot["tables"]))
                self.assertEqual({t:[x["v"]for x in rows]for t,rows in opened["tables"].items()},self.snapshot["tables"])
                before=len(self.rest.rows)
                self.assertEqual(rpc({"o":"demo_open","config":"ru-2026"},200)["b"],b)
                self.assertEqual(len(self.rest.rows),before)
                rpc({"o":"demo_open","config":"ru-2026","name":"other"},403)
                verified[0]=other
                second=rpc({"o":"demo_open","config":"ru-2026"},200)
                self.assertNotEqual(second["b"],b)
                rpc({"o":"demo_save","b":b,"r":1,"t":"cross","p":[["counterparties",1,"u",{"name":"Cross"}]]},403)
                verified[0]=ordinary
                rpc({"o":"demo_open","config":"ru-2026"},403)
                rpc({"o":"open","name":DEMO_BOOK_NAME},403)
                rpc({"o":"seed","name":DEMO_BOOK_NAME,"t":"reserved","snapshot":self.snapshot},403)
                verified[0]=guest
                self.rest.row_created_at=ts(clock[0])
                patch1={"o":"demo_save","b":b,"r":1,"t":"name","p":[["counterparties",1,"u",{"name":"Edited demo"}]]}
                self.assertEqual(rpc(patch1,200)["r"],2)
                self.assertEqual(rpc(patch1,200)["r"],2)  # exact receipt, even while throttled
                patch2={"o":"demo_save","b":b,"r":2,"t":"name2","p":[["counterparties",1,"u",{"name":"Edited again"}]]}
                rpc(patch2,429)
                clock[0]+=2
                with patch.object(storage,"DEMO_MAX_REVISIONS",2):rpc(patch2,403)
                rows=sum(len(v)for v in self.snapshot["tables"].values())
                with patch.object(storage,"DEMO_MAX_ROWS",rows):
                    rpc({"o":"demo_save","b":b,"r":2,"t":"row-cap","p":[["items",999,"c",{"ord":999*1024,"name":"Too many"}]]},403)
                with patch.object(storage,"DEMO_MAX_DATA_OPS",1):
                    rpc({"o":"demo_save","b":b,"r":2,"t":"op-cap","p":[["counterparties",1,"u",{"name":"A"}],["counterparties",2,"u",{"name":"B"}]]},400)
                self.assertEqual(rpc(patch2,200)["r"],3)
                again=rpc({"o":"demo_open","config":"ru-2026"},200)
                self.assertEqual(again["r"],3);self.assertEqual(again["tables"]["counterparties"][0]["v"]["name"],"Edited again")
                self.assertEqual(rpc({"o":"demo_page","b":b,"r":3,"t":"counterparties"},200)["rows"][0]["v"]["name"],"Edited again")
                # Expired anonymous demo cannot even read, and a forged
                # account/header cannot revive it. Only Account.get is called.
                clock[0]=now+3601;before=len(provider)
                rpc({"o":"demo_open","config":"ru-2026"},403)
                self.assertEqual(len(provider),before)
                # Read-only cleanup inventory is exact to the expired demo
                # namespace. No deletes or session revocation from app RPC.
                from demo_cleanup import expired_demo_plan,CLEANUP_GRACE_SECONDS
                cleanup=Tables(self.rest,"ledger-normalized-test")
                with self.assertRaises(PermissionError):
                    expired_demo_plan(cleanup,guest,{"guest-a"},now+3601,"ru-2026")
                with self.assertRaises(PermissionError):
                    expired_demo_plan(cleanup,guest,{"guest-b"},now+3600+CLEANUP_GRACE_SECONDS,"ru-2026")
                plan=expired_demo_plan(cleanup,guest,{"guest-a"},now+3600+CLEANUP_GRACE_SECONDS,"ru-2026")
                self.assertEqual(plan["revoke_sessions_for"],guest["$id"])
                self.assertTrue(plan["delete_disposable_account"])
                self.assertIn(["books",b],plan["delete_rows"])
                self.assertNotIn(["books",second["b"]],plan["delete_rows"])
                for table,row_id in plan["delete_rows"]:
                    row=self.rest.rows[table,row_id]
                    if "book_key" in row:self.assertEqual(row["book_key"],b)
                self.assertEqual(len(plan["delete_rows"]),rows+3+3) # native rows, three receipts, seed/book/account
                self.assertFalse(any(m=="DELETE" for m,_,_ in self.rest.requests))

    def test_public_anonymous_demo_global_slots_and_cleanup(self):
        import main as function
        import store as storage
        from public_demo import MAX_PUBLIC_DEMOS,admit,slot_identity
        from demo_cleanup import clean_public_slot,CLEANUP_GRACE_SECONDS
        now=time.time();clock=[now]
        created=datetime.datetime.fromtimestamp(now-30,datetime.timezone.utc).isoformat()
        guest={"$id":"guest-a","$createdAt":created,"status":True,"email":"","phone":""}
        verified=[guest];session=[{"provider":"anonymous","userId":"guest-a"}]
        calls=[]
        class Req:
            headers={"x-appwrite-user-jwt":"session","x-appwrite-key":"dynamic"};body_text=""
        class Res:
            @staticmethod
            def json(body,status,headers):return body,status,headers
        class Context:req=Req();res=Res()
        def fake_transport(endpoint,project,headers,deadline):
            if "X-Appwrite-JWT" in headers:
                return lambda m,p,b:verified[0] if p=="/account" else session[0]
            def request(method,path,body):
                calls.append((method,path))
                return self.rest(method,path.replace("/tablesdb/"+function.OWNER_QA_DATABASE+"/","/tablesdb/ledger-normalized-test/",1),body)
            return request
        env={"LEDGER_V5_PUBLIC_DEMO_ENABLED":"anonymous-demo-only",
             "APPWRITE_FUNCTION_API_ENDPOINT":function.OWNER_QA_ENDPOINT,
             "APPWRITE_FUNCTION_PROJECT_ID":function.OWNER_QA_PROJECT,
             "LEDGER_V5_PUBLIC_DEMO_DATABASE":function.OWNER_QA_DATABASE,
             "LEDGER_V5_REVIEWED_EXAMPLE_CONFIG":"ru-2026",
             "LEDGER_V5_REVIEWED_SEED_SHA":digest(self.snapshot)}
        def rpc(body,expected):
            Context.req.body_text=json.dumps(body)
            reply,code,_=function.main(Context());self.assertEqual(code,expected,reply)
            return reply.get("result")
        for extra in ({"LEDGER_V5_OWNER_QA_ENABLED":"owner-internal-qa-only"},{"LEDGER_V5_PUBLIC_DEMO_DATABASE":"ledger-normalized-test"},{"APPWRITE_FUNCTION_PROJECT_ID":"wrong"},{"LEDGER_V5_OWNER_QA_USERS":"guest-a"}):
            with self.assertRaises(ValueError):function.qualification({**env,**extra})
        with tempfile.TemporaryDirectory() as work:
            package=Path(work);(package/"reviewed-example.json").write_bytes(canonical(self.snapshot))
            with patch.dict("os.environ",env,clear=True),patch.object(function,"transport",fake_transport),patch.object(function,"__file__",str(package/"main.py")),patch.object(storage.time,"time",lambda:clock[0]):
                rpc({"o":"open","name":"arbitrary"},403);self.assertEqual(calls,[])
                session[0]["provider"]="email";rpc({"o":"demo_open","config":"ru-2026"},403);self.assertEqual(calls,[])
                session[0]["provider"]="anonymous";verified[0]={**guest,"email":"other@example.invalid"}
                rpc({"o":"demo_open","config":"ru-2026"},403);self.assertEqual(calls,[])
                verified[0]=guest
                opened=rpc({"o":"demo_open","config":"ru-2026"},200)
                b=opened["b"];self.assertEqual(rpc({"o":"demo_open","config":"ru-2026"},200)["b"],b)
                db=Tables(self.rest,"ledger-normalized-test")
                # Concurrent same principal must consume exactly one slot.
                others=[{**guest,"$id":"other-"+str(i)} for i in range(MAX_PUBLIC_DEMOS-1)]
                with ThreadPoolExecutor(max_workers=8) as pool:
                    rows=list(pool.map(lambda a:admit(Tables(self.rest,"ledger-normalized-test"),a,"ru-2026",digest(self.snapshot),True),others+[others[0]]*4))
                self.assertEqual(len({r["$id"] for r in rows}),MAX_PUBLIC_DEMOS-1)
                self.assertEqual(len([1 for t,r in self.rest.rows if t=="demo_slots"]),MAX_PUBLIC_DEMOS)
                verified[0]={**guest,"$id":"extra"};session[0]["userId"]="extra"
                rpc({"o":"demo_open","config":"ru-2026"},429)
                self.assertEqual(len([1 for t,r in self.rest.rows if t=="books"]),1)
                verified[0]=others[0];session[0]["userId"]=others[0]["$id"]
                rpc({"o":"demo_page","b":b,"r":1,"t":"counterparties"},403)
                # Data cleanup is exact and resumes after a partial failure.
                clock[0]=now+3600+CLEANUP_GRACE_SECONDS+1
                slot=db.list("demo_slots",{"identity":slot_identity(guest,"ru-2026",digest(self.snapshot))["identity"]})[0]["$id"]
                users={"guest-a":guest};revoked=[]
                from cleanup_public_demo import sweep
                admin_calls=[]
                def admin(method,path,body):
                    admin_calls.append((method,path))
                    if path.startswith("/users/identities?"):return {"total":0,"identities":[]}
                    if path=="/users/guest-a/passkeys":return {"total":0,"passkeys":[]}
                    if path=="/users/guest-a/memberships":return {"total":0,"memberships":[]}
                    if path=="/users/guest-a/sessions":return {"total":1,"sessions":[{"provider":"anonymous","userId":"guest-a"}]}
                    if path.startswith("/users/"):
                        if path=="/users/guest-a":return users["guest-a"]
                        raise HTTPFailure(404)
                    return self.rest(method,path.replace("/tablesdb/"+function.OWNER_QA_DATABASE+"/","/tablesdb/ledger-normalized-test/",1),body)
                intact=deepcopy(self.rest.rows)
                counts=sweep(admin,clock[0],False)
                self.assertEqual(counts["expired"],MAX_PUBLIC_DEMOS)
                self.assertEqual(counts["cleaned"],0)
                self.assertEqual(self.rest.rows,intact)
                self.assertTrue(all(m=="GET" for m,_ in admin_calls))
                users["guest-a"]={**guest,"email":"converted@example.invalid"}
                with self.assertRaises(PermissionError):sweep(admin,clock[0],True)
                self.assertEqual(self.rest.rows,intact)
                users["guest-a"]=guest
                cleanup=lambda:clean_public_slot(db,slot,users.get,lambda uid:users.pop(uid),revoked.append,clock[0])
                original=db.delete
                def dropped(t,r):
                    original(t,r);raise ConnectionError("lost deletion acknowledgment")
                db.delete=dropped
                with self.assertRaises(ConnectionError):cleanup()
                self.assertIsNotNone(db.get("demo_slots",slot))
                db.delete=original;self.assertTrue(cleanup());self.assertFalse(cleanup())
                self.assertNotIn("guest-a",users);self.assertEqual(len([1 for t,r in self.rest.rows if t=="demo_slots"]),MAX_PUBLIC_DEMOS-1)
                self.assertFalse(any(row.get("book_key")==b for row in self.rest.rows.values()))
    def test_demo_expiry_between_stage_and_commit_never_commits(self):
        import store as storage
        self.seed();clock=[1000.0]
        def late(method,path,body):
            reply=self.rest(method,path,body)
            if method=="POST" and path.endswith("/operations"):clock[0]=1002.0
            return reply
        db=Tables(late,"ledger-normalized-test")
        row=next(r for (t,_),r in self.rest.rows.items() if t=="n_counterparties")
        before=deepcopy(self.rest.rows);self.rest.requests.clear()
        with patch.object(storage.time,"time",lambda:clock[0]):
            with self.assertRaises(PermissionError):
                db.atomic([("update","n_counterparties",row["$id"],{"name":"Expired"})],expires_at=1001.0)
        self.assertEqual(self.rest.rows,before)
        self.assertFalse(any(m=="PATCH" and x and x.get("commit") for m,_,x in self.rest.requests))
        self.assertTrue(any(m=="PATCH" and x and x.get("rollback") for m,_,x in self.rest.requests))
    def test_identity_new_generation_and_unapproved_seed(self):
        b=self.seed()["b"]
        other={**ACCOUNT,"$createdAt":"2026-12-02T10:00:00.000+00:00"}
        with self.assertRaises(PermissionError):self.store().save(other,b,1,"cross",[["counterparties",1,"u",{"name":"Cross"}]])
        with self.assertRaises(KeyError):self.store().open(other,"ru-2026:Romashka")
        forged=deepcopy(self.snapshot);forged["tables"]["documents"][0]["comment"]="fabricated"
        n=len(self.rest.rows)
        with self.assertRaises(ValueError):self.store().seed(ACCOUNT,"ru-2026:forged","seed",forged)
        self.assertEqual(len(self.rest.rows),n)


if __name__=="__main__":unittest.main()
