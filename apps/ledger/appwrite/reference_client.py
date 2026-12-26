"""QA-only independent Appwrite oracle for Ledger. Not part of packaged applications."""
import concurrent.futures
import hashlib
import http.cookiejar
import json
import math
import re
import struct
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import uuid
from pathlib import Path
import xml.etree.ElementTree as ET

ENDPOINT = "https://fra.cloud.appwrite.io/v1"
PROJECT = "6b2eb951002b271cdaaa"
DB = "ledger"
META = "book_revisions"
MAX_BYTES = 192 * 1024 * 1024

def encoded(x):
    return json.dumps(x, separators=(",", ":"), sort_keys=True, ensure_ascii=False, allow_nan=False).encode()

def digest(x):
    return hashlib.sha256(encoded(x)).hexdigest()

class Failure(Exception): pass
class ApiFailure(Failure):
    def __init__(self,status,reason):
        self.status=status
        super().__init__(f"Appwrite returned {status} ({reason}).")

class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self,*args,**kwargs): return None

class Appwrite:
    def __init__(self):
        self.authenticated=False
        self.namespace=None
        self.jar=http.cookiejar.CookieJar()
        self.http=urllib.request.build_opener(NoRedirect(),urllib.request.ProxyHandler({}),urllib.request.HTTPCookieProcessor(self.jar))
    def request(self,method,path,body=None,queries=None):
        data=encoded(body) if body is not None else None
        if queries: path+="?"+urllib.parse.urlencode([("queries[]",json.dumps(q,separators=(",",":"))) for q in queries])
        req=urllib.request.Request(ENDPOINT+path,data=data,method=method,headers={"X-Appwrite-Project":PROJECT,"Content-Type":"application/json","Accept":"application/json"})
        # Only 429 is safe to replay automatically, as the service refused the request.
        # Never blindly retry a side-effecting call after a network error or timeout.
        deadline=time.monotonic()+145
        while True:
            try:
                with self.http.open(req,timeout=25) as res:
                    raw=res.read(16*1024*1024+1)
                    if len(raw)>16*1024*1024: raise Failure("Appwrite response exceeds the configured page limit.")
                    return json.loads(raw) if raw else {}
            except urllib.error.HTTPError as e:
                if e.code==429 and path.startswith("/tablesdb/"):
                    try:delay=max(1,float(e.headers.get("Retry-After") or 0),float(e.headers.get("X-RateLimit-Reset") or 0)-time.time()+1)
                    except (ValueError,TypeError):delay=61
                    if delay<=1:delay=61
                    if time.monotonic()+delay < deadline:
                        e.close();time.sleep(delay);continue
                try: reason=json.loads(e.read(4096)).get("type","request_error")
                except (ValueError,AttributeError): reason="request_error"
                raise ApiFailure(e.code,reason if isinstance(reason,str) and reason.replace("_","").isalnum() else "request_error") from None
            except (OSError,ValueError) as e:
                raise Failure("The Appwrite service could not be reached or returned an invalid response.") from e
    def login(self,email,password,signup):
        if signup:self.request("POST","/account",{"userId":"unique()","email":email,"password":password})
        self.request("POST","/account/sessions/email",{"email":email,"password":password})
        self.authenticated=True
        user=self.request("GET","/account")["$id"]
        call=self.request("POST","/functions/ledger-namespace/executions",{"async":False,"method":"POST"})
        if call.get("responseStatusCode")!=200 or call.get("status")!="completed":
            raise Failure("The private namespace service is unavailable; your book was not opened.")
        ns=json.loads(call["responseBody"]).get("namespace")
        if not isinstance(ns,str) or not re.fullmatch(r"[a-f0-9]{64}",ns):
            raise Failure("Invalid private book namespace.")
        self.namespace=ns
        return user
    def logout(self):
        try: self.request("DELETE","/account/sessions/current")
        finally: self.jar.clear();self.authenticated=False;self.namespace=None
    def rows(self,table):
        return f"/tablesdb/{DB}/tables/{table}/rows"
    def create(self,table,row_id,data,permissions):
        return self.request("POST",self.rows(table),{"rowId":row_id,"data":data,"permissions":permissions})
    def find(self,table,queries):
        return self.request("GET",self.rows(table),queries=queries)["rows"]
    def get(self,table,row_id):
        return self.request("GET",self.rows(table)+"/"+row_id)

def q(method,attribute=None,values=None):
    ans={"method":method}
    if attribute is not None: ans["attribute"]=attribute
    if values is not None: ans["values"]=values
    return ans

def model(generation=2):
    if generation not in (2,3):raise Failure("Unsupported Ledger format.")
    name="ledger_appwrite_schema.json" if generation==2 else "ledger_appwrite_schema_v3.json"
    return json.loads((Path(__file__).resolve().parents[1]/"tests/fixtures/appwrite-legacy"/name).read_text())

def convert(raw,kind):
    if kind in ("integer","int64"): return int(raw)
    if kind=="double":
        v=float(raw)
        if not math.isfinite(v): raise Failure("Nonfinite accounting value.")
        return v
    if kind=="boolean":
        if isinstance(raw,bool): return raw
        if raw.lower() not in ("0","1","true","false","yes","no"): raise Failure("Invalid Boolean field.")
        return raw.lower() in ("1","true","yes")
    return raw

def table_checksum(rows,fields):
    # Typed data; do not rely on implementation-specific JSON binary64 spelling.
    h=hashlib.sha256(b"ledger-rows-v2;")
    def token(v):
        b=v if isinstance(v,bytes) else v.encode()
        h.update(str(len(b)).encode()+b":"+b)
    for row in rows:
        token(str(len(row)))
        for k in sorted(row):
            token(k);v=row[k]
            if fields[k]=="double":token(struct.pack(">d",float(v) if v else 0.0))
            elif fields[k]=="boolean":token("1" if v else "0")
            else:token(str(v))
    return h.hexdigest()
def verify_archive(tables):
    # Independent reference decoder. No native renderer or production data.
    import base64,binascii
    def indexed(rows):
        out={r["id"]:r for r in rows}
        if len(out)!=len(rows) or any(type(i) is not int or i<=0 for i in out):raise Failure("Invalid archive identity.")
        return out
    orig=indexed(tables["issued_originals"]);docs=indexed(tables["documents"]);posts=indexed(tables["posting_revisions"])
    if not orig:raise Failure("Empty issued-original generation.")
    seen=set();groups={}
    for i,r in orig.items():
        doc=docs.get(r.get("document_id"));rev=posts.get(r.get("posting_revision_id"))
        if not doc or not rev or not doc.get("posted") or not doc.get("exact_money") or rev.get("document_id")!=doc["id"] or rev.get("action")!="post" or not rev.get("exact_money") or not rev.get("lines_captured"):raise Failure("Invalid issued posting identity.")
        if any(type(doc.get(f)) is not int or type(rev.get(f)) is not int or doc[f]!=rev[f] for f in ("doc_type_id","amount_minor","vat_minor","total_minor")) or doc["doc_type_id"]<=0:raise Failure("Issued posting amounts or type no longer match their source.")
        if doc["id"] in seen or doc.get("number")!=r.get("document_number") or rev.get("number")!=r.get("document_number") or doc.get("date")!=r.get("document_date") or rev.get("date")!=r.get("document_date"):raise Failure("Invalid issued document identity.")
        if not 0<r.get("size",0)<=1048576 or r.get("form_id",0)<=0 or not re.fullmatch(r"[a-f0-9]{64}",r.get("sha256","")) or not re.fullmatch(r"[a-f0-9]{64}",r.get("template_sha256","")) or not r.get("filename") or not r.get("configuration") or len(r.get("issued_utc",""))!=20:raise Failure("Invalid original metadata.")
        seen.add(doc["id"]);groups[i]={}
    for _,r in indexed(tables["issued_original_chunks"]).items():
        a=orig.get(r.get("original_id"));ordinal=r.get("ordinal",-1)
        if not a or ordinal<0 or ordinal*1533>=a["size"] or ordinal in groups[a["id"]]:raise Failure("Invalid original chunk identity.")
        text=r.get("data","")
        try:raw=base64.b64decode(text,validate=True)
        except (binascii.Error,ValueError):raise Failure("Invalid original base64.") from None
        if base64.b64encode(raw).decode()!=text or len(raw)!=min(a["size"]-ordinal*1533,1533):raise Failure("Invalid original chunk size.")
        groups[a["id"]][ordinal]=raw
    for i,r in orig.items():
        group=groups[i]
        try:raw=b"".join(group[n] for n in range((r["size"]+1532)//1533))
        except KeyError:raise Failure("Missing original payload.") from None
        if len(raw)!=r["size"] or hashlib.sha256(raw).hexdigest()!=r["sha256"]:raise Failure("Original integrity check failed.")

def parse_xml(data, schema):
    if len(data)>MAX_BYTES or b'<!DOCTYPE' in data.upper(): raise Failure("Unsupported or oversized infobase.")
    root=ET.fromstring(data)
    version="10" if "issued_originals" in schema else "8"
    if root.tag!="ib" or root.get("orion-version")!=version or set(root.attrib)-{"orion-version","orion-history"}:raise Failure("Unsupported Ledger schema version.")
    out={name:[] for name in schema}; seen=set()
    for tab in root:
        if tab.tag not in schema or tab.tag in seen:raise Failure("Unknown or duplicate persistent table.")
        seen.add(tab.tag); fields=schema[tab.tag]; ids=set()
        for row in tab:
            vals=dict(row.attrib)
            for child in row:
                if child.tag in vals or len(child):raise Failure("Invalid nested Ledger field.")
                vals[child.tag]=child.text or ""
            if vals.keys()-fields.keys():raise Failure("Unrecognized field in Ledger data.")
            item={k:convert(v,fields[k]) for k,v in vals.items()}
            if "id" not in item or item["id"] in ids:raise Failure("Missing or duplicate native row id.")
            ids.add(item["id"]);out[tab.tag].append(item)
    if version=="10":verify_archive(out)
    return dict(root.attrib),out

def as_xml(meta, rows):
    root=ET.Element("ib",meta)
    for t,items in rows.items():
        tab=ET.SubElement(root,t)
        for obj in items:
            ET.SubElement(tab,"row",{k:("true" if v else "false") if isinstance(v,bool) else str(v) for k,v in obj.items()})
    return ET.tostring(root, encoding="utf-8",xml_declaration=True)

class Books:
    def __init__(self,api,user,config,book,schema=None,*,allow_issued=False):
        if not book or len(book)>100:raise Failure("Choose a book name of 1–100 characters.")
        self.api=api;self.config=config;self.user=user;self.schema=schema or model();self.schemas={2:self.schema}
        if allow_issued:self.schemas[3]=model(3)
        # Caller IDs and book names are not secrets. Namespace derives from the authenticated
        # account in a scope-free function, so simultaneous first opens share one namespace
        # and a second tenant cannot compute this tenant's revision IDs from public metadata.
        if not self.api.namespace: raise Failure("A private account namespace is required.")
        self.key=digest(["book-v2",self.api.namespace,config,book])[:36]
        self.acl=[f'read("user:{user}")']
        self.rev=0;self.man=None
        self.pending=None  # reconcile an uncertain commit; never replay postings
    def rev_id(self,rev):return digest([self.key,rev])[:36]
    def own(self,row):
        if row.get("$permissions")!=self.acl:raise Failure("Unexpected permissions on a cloud record.")
        return row
    def head(self):
        rows=self.api.find(META,[q("equal","book_key",[self.key]),q("orderDesc","revision"),q("limit",values=[1])])
        if not rows:return 0,None
        row=self.own(rows[0]);rev=row["revision"]
        if row.get("$id")!=self.rev_id(rev) or not isinstance(rev,int) or rev<1:raise Failure("Invalid revision identity.")
        return rev,json.loads(row["manifest"])
    def read_table(self,item):
        t,entry=item
        if not isinstance(entry,dict) or not isinstance(entry.get("count"),int) or entry["count"]<0:raise Failure("Invalid snapshot manifest.")
        if "parts" in entry:
            if t not in ("issued_originals","issued_original_chunks") or "id" in entry or not entry["parts"]:raise Failure("Invalid archive segments.")
            rows=[]
            for part in entry["parts"]:
                if "parts" in part or part.get("count",0)<=0:raise Failure("Invalid nested archive segment.")
                _,segment=self.read_table((t,part));rows.extend(segment)
            if len(rows)!=entry["count"] or table_checksum(rows,self.schema[t])!=entry["sha"]:raise Failure("Archive segment integrity check failed.")
            return t,rows
        rows=[];cursor=None
        while len(rows)<entry["count"]:
            qry=[q("equal","snapshot_id",[entry["id"]]),q("orderAsc","row_order"),q("limit",values=[100])]
            if cursor:qry.append(q("cursorAfter",values=[cursor]))
            more=self.api.find(t,qry)
            if not more:raise Failure("Incomplete snapshot.")
            for row in more:
                self.own(row)
                if row["snapshot_id"]!=entry["id"] or row["row_order"]!=len(rows):raise Failure("Invalid snapshot ordering.")
                rows.append({k:convert(row[k],self.schema[t][k]) for k in self.schema[t] if row.get(k) is not None})
            cursor=more[-1]["$id"]
        if len(rows)!=entry["count"] or table_checksum(rows,self.schema[t])!=entry["sha"]:raise Failure("Snapshot integrity check failed.")
        return t,rows
    def load(self):
        rev,man=self.head()
        if not rev:
            self.rev=0;self.man=None
            return as_xml({"orion-version":"8"},{"organizations":[{"id":1,"name":"My Organization"}]})
        version=man.get("v"); active=self.schemas.get(version)
        if not active or set(man["tables"])!=set(active) or man.get("root",{}).get("orion-version")!=("8" if version==2 else "10"):raise Failure("Incompatible cloud manifest.")
        self.schema=active
        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
            rows=dict(pool.map(self.read_table,man["tables"].items()))
        self.rev=rev;self.man=man
        data=as_xml(man["root"],rows);parse_xml(data,active);return data
    def example(self):
        if self.rev or self.head()[0]:raise Failure("This book already exists. Choose a new book name for the example.")
        from seed_examples import current_examples
        if self.config not in current_examples():raise Failure("This profile does not publish an authenticated example.")
        row=self.api.get("example_templates",self.config)
        content=row["source"].encode()
        bundled=(Path(__file__).resolve().parents[1]/"share"/"configurations"/self.config/"demo.xml").read_bytes()
        if row.get("$permissions")!=['read("users")'] or row.get("config")!=self.config or content!=bundled or hashlib.sha256(content).hexdigest()!=row.get("sha256"):
            raise Failure("The example does not match the shipped fixture.")
        return content

    def save(self,data):
        if len(data)>MAX_BYTES or b"<!DOCTYPE" in data.upper():raise Failure("Unsupported or oversized infobase.")
        native=ET.fromstring(data).get("orion-version");v={"8":2,"10":3}.get(native)
        schema=self.schemas.get(v)
        if not schema:raise Failure("Incompatible cloud manifest.")
        meta,tables=parse_xml(data,schema)
        current,manifest=self.head()
        if self.pending and manifest==self.pending and current==self.rev+1:
            if manifest["root"]!=meta or manifest["v"]!=v or any(table_checksum(tables[t],schema[t])!=manifest["tables"][t]["sha"] for t in schema):
                raise Failure("The previous save reached Appwrite. Reopen the book before applying different edits.")
            self.rev,self.man,self.pending=current,manifest,None
        if self.rev!=current or manifest!=self.man:
            raise Failure("Another session saved a newer revision. Your edits were not uploaded; reopen to see the new book.")
        previous=self.man["tables"] if self.man else {}
        self.schema=schema;bases={}
        if self.man and self.man["v"]==3:
            if v!=3:raise Failure("Issued originals cannot be downgraded.")
            for t in ("issued_originals","issued_original_chunks"):
                if table_checksum(tables[t],schema[t])==previous[t]["sha"]:continue
                _,old=self.read_table((t,previous[t]))
                if len(tables[t])<=len(old) or tables[t][:len(old)]!=old:raise Failure("Issued original changed, removed or reordered.")
                bases[t]=len(old)
        if v==3 and (not self.man or self.man["v"]==2):
            for t in ("issued_originals","issued_original_chunks"):
                self.api.find(t,[q("equal","snapshot_id",[uuid.uuid4().hex]),q("limit",values=[1])])
        entries={};stages=[]
        for t,rows in tables.items():
            checksum=table_checksum(rows,self.schema[t])
            if t in previous and previous[t]["sha"]==checksum:
                entries[t]=previous[t];continue
            snap=uuid.uuid4().hex
            if t in bases:
                suffix=rows[bases[t]:]
                parts=previous[t].get("parts",[previous[t]])+[{"id":snap,"sha":table_checksum(suffix,schema[t]),"count":len(suffix)}]
                entries[t]={"parts":parts,"sha":checksum,"count":len(rows)}
                stages.append((t,snap,suffix))
            else:
                entries[t]={"id":snap,"sha":checksum,"count":len(rows)}
                stages.append((t,snap,rows))
        def stage(chunk):
            t,snap,rows=chunk
            for i,row in enumerate(rows):
                self.api.create(t,uuid.uuid4().hex,{**row,"snapshot_id":snap,"row_order":i},self.acl)
        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
            for _ in pool.map(stage,stages):pass
        new={"root":meta,"tables":entries,"v":v}
        if new==self.man:return
        # The unique next-revision row is the atomic publish point. Staging is invisible to readers;
        # partial/conflicting stages can never select themselves or replace a committed revision.
        self.pending=new
        try:self.api.create(META,self.rev_id(self.rev+1),{"book_key":self.key,"revision":self.rev+1,"manifest":encoded(new).decode()},self.acl)
        except ApiFailure as e:
            if e.status!=409:raise
            current,manifest=self.head()
            if current!=self.rev+1 or manifest!=new:raise Failure("Concurrent edit; the committed book was not overwritten.") from None
        self.rev+=1;self.man=new;self.pending=None
