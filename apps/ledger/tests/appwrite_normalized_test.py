#!/usr/bin/env python3
"""Fresh normalized Appwrite REST/transaction mock. No actual Appwrite."""
import json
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
        self.lock=threading.RLock();self.lost_commit=False;self.partial_stage=False;self.barrier=None
    def _create(self,all_rows,t,row,data):
        if (t,row) in all_rows:raise HTTPFailure(409)
        for (table,_),old in all_rows.items():
            if table!=t:continue
            groups=[]
            if t=="books":groups=[("owner_generation","name_hash")]
            elif t=="account_generations":groups=[("generation",)]
            elif t=="n_revisions":groups=[("book_key","revision"),("book_key","token_hash")]
            elif t=="n_seed_intents":groups=[("book_key",)]
            elif t.startswith("n_"):groups=[("book_key","seed_key","id"),("book_key","seed_key","ord")]
            if any(all(old.get(k)==data.get(k) for k in keys)for keys in groups):raise HTTPFailure(409)
        rowdata={"$id":row,"$permissions":[],**deepcopy(data)}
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
                t,row,data=op["tableId"],op["rowId"],op["data"]
                if op["action"]=="create":self._create(staged,t,row,data)
                elif op["action"]=="update":
                    if (t,row) not in staged:raise HTTPFailure(409)
                    staged[t,row].update(data)
                elif op["action"]=="delete":del staged[t,row]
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
    raw=src.read_bytes().replace(b"<ib>",b'<ib orion-version="8">',1)
    return parse_native(raw)


class TestNormalized(unittest.TestCase):
    def setUp(self):
        self.rest=FakeREST();self.snapshot=sample()
    def store(self,max_open_rows=256):
        db=Tables(self.rest,"ledger-normalized-test")
        return Store(db,Registry(db),approved_seeds={digest(self.snapshot)},max_open_rows=max_open_rows)
    def seed(self):
        return self.store().seed(ACCOUNT,"Romashka","seed",self.snapshot)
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
for name in ("store","rest","schema","registry"):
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
    def test_seed_canonical_double_only(self):
        # Semantically identical DOUBLE values are canonical, but exact
        # integer/int64 data must never be coerced or silently rounded.
        store=self.store()
        alias=deepcopy(self.snapshot)
        from schema import schema_for
        fields=schema_for(8,store.schema)
        for t,rows in alias["tables"].items():
            for row in rows:
                for k,v in row.items():
                    if fields[t][k]["type"]=="double":row[k]=float(v) if v else -0.0
        self.assertEqual(store.seed(ACCOUNT,"Romashka","seed",alias)["r"],1)
        self.assertEqual(self.seed()["r"],1)
        bad=deepcopy(self.snapshot);bad["tables"]["entries"][0]["amount"]=9007199254740993
        before=len(self.rest.requests)
        with self.assertRaises(ValueError):store.seed(ACCOUNT,"bad","seed",bad)
        self.assertEqual(len(self.rest.requests),before)
    def test_seed_compact_edit_and_reopen(self):
        first=self.seed()
        self.assertEqual(self.seed(),first)
        with self.assertRaises(Conflict):self.store().seed(ACCOUNT,"Romashka","wrong",self.snapshot)
        opened=self.store().open(ACCOUNT,"Romashka")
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
        after=self.store().open(ACCOUNT,"Romashka")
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
        opened=self.store().open(ACCOUNT,"Romashka")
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
        self.assertEqual(self.store().open(ACCOUNT,"Romashka")["r"],1)
        self.assertEqual(self.store().save(ACCOUNT,b,1,"partial",[["counterparties",1,"u",{"name":"Retry"}]])["r"],2)
        for patch in (
            [["documents",1,"u",{"comment":"Rewrite posted"}]],
            [["entries",1,"u",{"amount":100.0}]],
            [["stock_operations",1,"c",{"ord":1024,"quantity_milli":1000}]],
            [["counterparties",1,"d",{}]],
        ):
            with self.assertRaises((ValueError,Conflict)):self.store().save(ACCOUNT,b,2,"malicious",patch)
        self.assertEqual(self.store().open(ACCOUNT,"Romashka")["r"],2)
    def test_compact_create_defaults_and_present_empty(self):
        b=self.seed()["b"];store=self.store()
        from schema import schema_for
        fields=schema_for(8,store.schema)["items"]
        names=sorted(k for k in fields if k!="id")
        zeros=[names.index("price")+1,names.index("sku")+1]
        p=[["items",999,"c",{"ord":999*1024,"name":"Review item"},zeros]]
        before=len(self.rest.requests)
        with self.assertRaises(ValueError):store.save(ACCOUNT,b,1,"bad-schema",p,h="wrong")
        self.assertEqual(len(self.rest.requests),before)
        invalid=deepcopy(p);invalid[0][3]["price"]=1.0
        with self.assertRaises(ValueError):store.save(ACCOUNT,b,1,"duplicate",invalid,h=store.schema_hash)
        self.assertEqual(store.save(ACCOUNT,b,1,"new-item",p,h=store.schema_hash)["r"],2)
        reopened=store.open(ACCOUNT,"Romashka")
        row=next(x["v"]for x in reopened["tables"]["items"]if x["v"]["id"]==999)
        self.assertEqual(row,{"id":999,"name":"Review item","price":0,"sku":""})
        self.assertNotIn("unit_id",row)
        # Native-version field projection is not allowed, even though physical
        # storage is the full typed superset.
        target=next(r for (t,_),r in self.rest.rows.items()if t=="n_documents")
        target["bank_transaction"]="unqualified-newer-evidence"
        with self.assertRaises(ValueError):store.open(ACCOUNT,"Romashka")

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
        # Omitting untouched source line fails, regardless of balanced header.
        for bad in (post[:-1],deepcopy(post)):
            if len(bad)==len(post):bad[-1][3]["amount_minor"]+=1
            before=len(self.rest.requests)
            with self.assertRaises(ValueError):store.save(ACCOUNT,b,2,"bad-post",bad)
            self.assertFalse(any(m=="POST" for m,_,_ in self.rest.requests[before:]))
        self.assertEqual(store.save(ACCOUNT,b,2,"ordinary-post",post)["r"],3)
        reopened=store.open(ACCOUNT,"Romashka")
        self.assertEqual([r["v"]for r in reopened["tables"]["doc_lines"]if r["v"]["document_id"]==10],exact)
        self.assertTrue(next(r["v"] for r in reopened["tables"]["documents"] if r["v"]["id"]==10)["posted"])
        with self.assertRaises(ValueError):store.save(ACCOUNT,b,3,"rewrite",[["doc_lines",lines[0]["id"],"u",{"amount_minor":1}]])
    def test_paged_exact_open_and_torn_read(self):
        self.seed()
        opened=self.store(10).open(ACCOUNT,"Romashka")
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
        self.assertEqual(self.store(10).open(ACCOUNT,"Romashka")["r"],2)
        with self.assertRaises(ValueError):self.store(10).page(ACCOUNT,b,2,"documents",999999)

    def test_function_auth_and_compact_envelope(self):
        import main as function
        class Req:
            headers={"x-appwrite-user-jwt":"session","x-appwrite-key":"dynamic","x-appwrite-user-id":"forged"}
            body_text=json.dumps({"o":"seed","name":"Romashka","t":"seed","snapshot":self.snapshot})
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
            Context.req.body_text=json.dumps({"o":"open","name":"Romashka","owner":"forged"})
            self.assertEqual(function.main(Context())[1],400)

    def test_owner_internal_gate_exact_environment_and_verified_allowlist(self):
        import main as function
        class Req:
            headers={"x-appwrite-user-jwt":"session","x-appwrite-key":"dynamic","x-appwrite-user-id":ACCOUNT["$id"]}
            body_text=json.dumps({"o":"open","name":"Missing QA book"})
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
            Context.req.body_text=json.dumps({"o":"open","name":"Missing QA book","owner":"unapproved-owner"})
            self.assertEqual(function.main(Context())[1],400);self.assertEqual(provider_paths,[])
            Context.req.body_text=json.dumps({"o":"open","name":"Missing QA book"})
            self.assertEqual(function.main(Context())[1],404)
            self.assertTrue(provider_paths);self.assertFalse(self.rest.rows)
            Context.req.body_text=json.dumps({"o":"seed","name":"Reviewed synthetic book","t":"qa-seed","snapshot":self.snapshot})
            result,status,_=function.main(Context());self.assertEqual(status,200)
            self.assertEqual(result["result"]["r"],1)
            self.assertTrue(self.rest.rows)
    def test_identity_new_generation_and_unapproved_seed(self):
        b=self.seed()["b"]
        other={**ACCOUNT,"$createdAt":"2026-12-02T10:00:00.000+00:00"}
        with self.assertRaises(PermissionError):self.store().save(other,b,1,"cross",[["counterparties",1,"u",{"name":"Cross"}]])
        with self.assertRaises(KeyError):self.store().open(other,"Romashka")
        forged=deepcopy(self.snapshot);forged["tables"]["documents"][0]["comment"]="fabricated"
        n=len(self.rest.rows)
        with self.assertRaises(ValueError):self.store().seed(ACCOUNT,"forged","seed",forged)
        self.assertEqual(len(self.rest.rows),n)


if __name__=="__main__":unittest.main()
