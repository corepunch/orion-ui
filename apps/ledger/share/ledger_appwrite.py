"""Private per-user Ledger TablesDB provider. Runtime uses account sessions only."""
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

def model():
    return json.loads(Path(__file__).with_name("ledger_appwrite_schema.json").read_text())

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

def parse_xml(data, schema):
    if len(data)>MAX_BYTES or b'<!DOCTYPE' in data.upper(): raise Failure("Unsupported or oversized infobase.")
    root=ET.fromstring(data)
    if root.tag!="ib" or root.get("orion-version")!="8" or set(root.attrib)-{"orion-version","orion-history"}:raise Failure("Unsupported Ledger schema version.")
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
    return dict(root.attrib),out

def as_xml(meta, rows):
    root=ET.Element("ib",meta)
    for t,items in rows.items():
        tab=ET.SubElement(root,t)
        for obj in items:
            ET.SubElement(tab,"row",{k:("true" if v else "false") if isinstance(v,bool) else str(v) for k,v in obj.items()})
    return ET.tostring(root, encoding="utf-8",xml_declaration=True)

class Books:
    def __init__(self,api,user,config,book,schema=None):
        if not book or len(book)>100:raise Failure("Choose a book name of 1–100 characters.")
        self.api=api;self.config=config;self.user=user;self.schema=schema or model()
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
        if len(rows)!=entry["count"] or digest(rows)!=entry["sha"]:raise Failure("Snapshot integrity check failed.")
        return t,rows
    def load(self):
        rev,man=self.head()
        if not rev:
            self.rev=0;self.man=None
            return as_xml({"orion-version":"8"},{"organizations":[{"id":1,"name":"My Organization"}]})
        if man.get("v")!=1 or set(man["tables"])!=set(self.schema):raise Failure("Incompatible cloud manifest.")
        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
            rows=dict(pool.map(self.read_table,man["tables"].items()))
        self.rev=rev;self.man=man
        return as_xml(man["root"],rows)
    def example(self):
        if self.rev or self.head()[0]:raise Failure("This book already exists. Choose a new book name for the example.")
        if self.config not in ("ru-2003","de-2003"):raise Failure("Examples are available for configurations ru-2003 and de-2003.")
        row=self.api.get("example_templates",self.config)
        content=row["source"].encode()
        bundled=(Path(__file__).parent/"configurations"/self.config/"demo.xml").read_bytes()
        if row.get("$permissions")!=['read("users")'] or row.get("config")!=self.config or content!=bundled or hashlib.sha256(content).hexdigest()!=row.get("sha256"):
            raise Failure("The example does not match the shipped fixture.")
        return content

    def save(self,data):
        meta,tables=parse_xml(data,self.schema)
        current,manifest=self.head()
        if self.pending and manifest==self.pending and current==self.rev+1:
            if manifest["root"]!=meta or any(digest(tables[t])!=manifest["tables"][t]["sha"] for t in self.schema):
                raise Failure("The previous save reached Appwrite. Reopen the book before applying different edits.")
            self.rev,self.man,self.pending=current,manifest,None
        if self.rev!=current or manifest!=self.man:
            raise Failure("Another session saved a newer revision. Your edits were not uploaded; reopen to see the new book.")
        previous=self.man["tables"] if self.man else {}
        entries={};stages=[]
        for t,rows in tables.items():
            checksum=digest(rows)
            if t in previous and previous[t]["sha"]==checksum:
                entries[t]=previous[t];continue
            snap=uuid.uuid4().hex;entries[t]={"id":snap,"sha":checksum,"count":len(rows)}
            stages.append((t,snap,rows))
        def stage(chunk):
            t,snap,rows=chunk
            for i,row in enumerate(rows):
                self.api.create(t,uuid.uuid4().hex,{**row,"snapshot_id":snap,"row_order":i},self.acl)
        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
            for _ in pool.map(stage,stages):pass
        new={"root":meta,"tables":entries,"v":1}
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

def packet(stream):
    n=stream.read(4)
    if len(n)!=4:raise EOFError
    size=struct.unpack("!I",n)[0]
    if size>MAX_BYTES:raise Failure("Cloud message is too large.")
    msg=stream.read(size)
    if len(msg)!=size:raise EOFError
    return msg

def reply(ok,data=b''):
    msg=(b'1' if ok else b'0')+data
    sys.stdout.buffer.write(struct.pack('!I',len(msg))+msg);sys.stdout.buffer.flush()

def serve():
    api=Appwrite();book=None
    try:
        while True:
            try:
                cmd=packet(sys.stdin.buffer)
                if cmd in (b'signup',b'login'):
                    config,name,email,password=(packet(sys.stdin.buffer).decode() for _ in range(4))
                    user=api.login(email,password,cmd==b'signup');del password
                    book=Books(api,user,config,name)
                    reply(True,book.load())
                elif cmd==b'example' and book:reply(True,book.example())
                elif cmd==b'save' and book:book.save(packet(sys.stdin.buffer));reply(True)
                elif cmd==b'quit':reply(True);return
                else: raise Failure("Unknown Ledger storage operation.")
            except Failure as e:reply(False,str(e).encode())
            except (KeyError,ValueError,TypeError,ET.ParseError):reply(False,b"Invalid Ledger cloud data.")
    except (EOFError,BrokenPipeError):pass
    finally:
        if api.authenticated:
            try:api.logout()
            except Failure:pass
if __name__=="__main__":serve()
