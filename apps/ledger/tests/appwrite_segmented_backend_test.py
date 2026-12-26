#!/usr/bin/env python3
"""Mock documented Appwrite REST operations. No actual network or credentials."""
import json
import sys
import unittest
from copy import deepcopy
from pathlib import Path
from unittest.mock import patch
from urllib.parse import urlparse,parse_qs

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"appwrite/segmented"))
from appwrite_backend import AppwriteStore,HTTPFailure,SEGMENTS,REVISIONS
from prototype import Conflict,segment_book
from appwrite_segmented_protocol_test import fixture,edited
import main as function

SECRET=b"synthetic-only-test-secret-00000"


class REST:
    def __init__(self):
        self.rows={}
        self.calls=[]
        self.fail=None
        self.lost=None
        self.bad_reply=None
        self.page_size=2 # force pagination even when caller requests four
    def __call__(self,method,path,body):
        self.calls.append((method,path,deepcopy(body)))
        url=urlparse(path);parts=url.path.split("/")
        assert parts[1:3]==["tablesdb","ledger-v4-qualification-test"] and parts[3]=="tables" and parts[5]=="rows",path
        t=parts[4]
        assert t in (SEGMENTS,REVISIONS)
        if method=="GET" and len(parts)==7:
            try:return deepcopy(self.rows[t,parts[6]])
            except KeyError:raise HTTPFailure(404)
        if method=="GET":
            q=parse_qs(url.query)
            assert q["ttl"]==["0"] and q["total"]==["false"]
            qs=[json.loads(x) for x in q["queries[]"]]
            assert any(r.get("attribute")=="book_key" and r["method"]=="equal" for r in qs)
            limit=25;cursor=None
            out=[deepcopy(x) for (table,_),x in self.rows.items() if table==t]
            for r in qs:
                meth=r["method"]
                if meth=="equal":out=[x for x in out if x[r["attribute"]] in r["values"]]
                if meth=="limit":limit=r["values"][0]
                if meth=="orderAsc":out.sort(key=lambda x:x[r["attribute"]])
                if meth=="orderDesc":out.sort(key=lambda x:x[r["attribute"]],reverse=True)
                if meth=="cursorAfter":cursor=r["values"][0]
            if cursor:
                idx=next((i for i,r in enumerate(out) if r["$id"]==cursor),None)
                if idx is None:raise AssertionError("cursor missing")
                out=out[idx+1:]
            return {"rows":out[:min(limit,self.page_size)]}
        assert method=="POST", "immutable storage must never perform update/upsert/delete"
        if self.fail==t:
            self.fail=None;raise HTTPFailure(503)
        incoming=body["rows"] if "rows" in body else [{"$id":body["rowId"],"$permissions":body["permissions"],**body["data"]}]
        assert t!=REVISIONS or len(incoming)==1
        assert t!=SEGMENTS or 1<=len(incoming)<=4
        for row in incoming:
            assert row["$permissions"]==[] and len(row["$id"])<=36
            if (t,row["$id"]) in self.rows:raise HTTPFailure(409)
            if t==REVISIONS:
                for (table,_),old in self.rows.items():
                    if table==t and old["book_key"]==row["book_key"] and (old["revision"]==row["revision"] or old["token_hash"]==row["token_hash"]):
                        raise HTTPFailure(409)
        for row in incoming:self.rows[t,row["$id"]]=deepcopy(row)
        if self.lost==t:
            self.lost=None
        self.bad_reply=None;raise ConnectionError("synthetic dropped response")
        if self.bad_reply==t:
            self.bad_reply=None;return {}
        return {"rows":incoming} if "rows" in body else incoming[0]


class TestAppwrite(unittest.TestCase):
    def setUp(self):
        self.rest=REST()
        self.book=fixture()
    def call(self,op,data,who="user-a"):
        return AppwriteStore(self.rest,"ledger-v4-qualification-test",SECRET).handle(who,op,{"book":"romashka",**data})
    def stage_initial(self):
        manifest,segments=segment_book(self.book)
        keys=list(segments)
        for i in range(0,len(keys),4):
            records=[]
            for t,h in keys[i:i+4]:
                rows=segments[t,h]
                records.append({"table":t,"hash":h,"bucket":(rows[0]["id"]-1)//128,"base_hashes":[],
                                "remove_ids":[],"changes":rows})
            self.assertTrue(self.call("stage_delta",{"expected":0,"segments":records}))
        return {"expected":0,"token":"initial","manifest":manifest,"root":{"orion-version":"8"}}
    def stage_edit(self,initial):
        manifest=initial["manifest"];changed=edited(self.book)
        new,segments=segment_book(changed)
        prior=manifest["documents"]["segments"][0]
        ref=new["documents"]["segments"][0]
        record={"table":"documents","hash":ref["hash"],"bucket":ref["bucket"],"base_hashes":[prior["hash"]],
                "remove_ids":[],"changes":[row for row in changed["documents"] if row not in self.book["documents"]]}
        self.assertEqual(len(record["changes"]),1)
        self.call("stage_delta",{"expected":1,"segments":[record]})
        return {"expected":1,"token":"edit","patch":{"documents":{"buckets":[{"bucket":ref["bucket"],"segments":[ref]}]}},
                "root":{"orion-version":"8"}},new,segments
    def test_scoped_pagination_durable_create_and_lost_ack(self):
        self.rest.lost=SEGMENTS
        initial=self.stage_initial() # lost stage ack resolved only if all rows exact
        self.assertEqual(self.call("head",{}),0)
        self.assertEqual(self.call("commit",initial),1)
        self.assertEqual(self.call("head",{},"user-b"),0)
        with self.assertRaises((KeyError,PermissionError)):self.call("manifest",{"revision":1},"user-b")
        post_count=sum(m=="POST" for m,_,_ in self.rest.calls)
        self.assertEqual(self.call("commit",initial),1)
        self.assertEqual(post_count,sum(m=="POST" for m,_,_ in self.rest.calls))
        request,new,segments=self.stage_edit(initial)
        self.rest.fail=REVISIONS
        with self.assertRaises(Conflict):self.call("commit_patch",request)
        self.assertEqual(self.call("head",{}),1)
        self.rest.lost=REVISIONS
        self.assertEqual(self.call("commit_patch",request),2)
        self.assertEqual(self.call("commit_patch",request),2)
        self.assertEqual(len([1 for t,_ in self.rest.rows if t==REVISIONS]),2)
        with self.assertRaises(Conflict):self.call("commit_patch",{**request,"token":"stale"})
        with self.assertRaises(Conflict):self.call("commit_patch",{**request,"patch":{}})
        self.assertEqual(self.call("manifest",{"revision":1})["manifest"],initial["manifest"])
        self.assertEqual(self.call("manifest",{"revision":2})["manifest"],new)
        for t,desc in new.items():
            for r in desc["segments"]:
                self.assertEqual(self.call("segment",{"revision":2,"table":t,"hash":r["hash"]}),segments[t,r["hash"]])
        self.assertTrue(any("cursorAfter" in json.dumps([json.loads(x) for x in parse_qs(urlparse(p).query).get("queries[]",[])]) for m,p,b in self.rest.calls if m=="GET"))
        self.assertTrue(all(m in ("GET","POST") for m,_,_ in self.rest.calls))
    def test_acl_corruption_and_private_stage_rejection(self):
        initial=self.stage_initial()
        self.assertEqual(self.call("commit",initial),1)
        ref=initial["manifest"]["documents"]["segments"][0]
        with self.assertRaises(PermissionError):
            self.call("segment",{"revision":1,"table":"documents","hash":"a"*64})
        with self.assertRaises(PermissionError):
            self.call("head",{"owner":"user-b"})
        for key,row in self.rest.rows.items():
            if key[0]==SEGMENTS and row["digest"]==ref["hash"]:
                row["$permissions"]=['read("users")'];break
        with self.assertRaises(PermissionError):
            self.call("segment",{"revision":1,"table":"documents","hash":ref["hash"]})
    def test_publish_unique_slot_and_token(self):
        initial=self.stage_initial()
        self.assertEqual(self.call("commit",initial),1)
        request,_,_=self.stage_edit(initial)
        self.assertEqual(self.call("commit_patch",request),2)
        with self.assertRaises(Conflict):self.call("commit_patch",{**request,"token":"competitor"})
        # Reused token with new base cannot create revision 3.
        with self.assertRaises(Conflict):self.call("commit_patch",{**request,"expected":2})
        self.assertEqual(self.call("head",{}),2)
    def test_strict_revision_manifest_and_ambiguous_success(self):
        initial=self.stage_initial()
        for bad in (False, True, 0.0, 1.0, -1, 2147483647, 2**53):
            calls=len(self.rest.calls)
            with self.assertRaises(ValueError):self.call("commit",{**initial,"expected":bad})
            self.assertEqual(len(self.rest.calls),calls)
        for field,bad in (("order",[True]),("count",1.0),("bucket",False)):
            invalid=deepcopy(initial);descriptor=invalid["manifest"]["asset_lines"]
            if field=="order":descriptor["order"]=bad
            else:descriptor["segments"][0][field]=bad
            calls=len(self.rest.calls)
            with self.assertRaises(ValueError):self.call("commit",invalid)
            self.assertEqual(len(self.rest.calls),calls)
        self.rest.bad_reply=REVISIONS
        self.assertEqual(self.call("commit",initial),1)
        self.assertEqual(self.call("commit",initial),1)
        self.assertEqual(len([1 for t,_ in self.rest.rows if t==REVISIONS]),1)

    def test_schema_receipt_contract(self):
        from verify_schema import verify,SPEC
        document=json.loads(SPEC.read_text());db="ledger-v4-qualification-test"
        meta={}
        for t in document["tables"]:
            meta[t["id"]]={"$id":t["id"],"databaseId":db,"rowSecurity":True,"enabled":True,"$permissions":[],
                "columns":[{**c,"status":"available"} for c in t["columns"]],
                "indexes":[{**i,"status":"available"} for i in t["indexes"]]}
        self.assertEqual(len(verify(db,meta)),64)
        for field,value in (("$permissions",["read(any)"]),("rowSecurity",False)):
            invalid=deepcopy(meta);invalid[REVISIONS][field]=value
            with self.assertRaises(ValueError):verify(db,invalid)
        invalid=deepcopy(meta);invalid[REVISIONS]["indexes"][1]["type"]="key"
        with self.assertRaises(ValueError):verify(db,invalid)
        with self.assertRaises(ValueError):verify("ledger",meta)

    def test_function_disabled_and_jwt_boundary(self):
        class Req:
            headers={"x-appwrite-user-jwt":"session-test","x-appwrite-key":"ephemeral-test","x-appwrite-user-id":"forged"}
            body_text=json.dumps({"operation":"head","request":{"book":"romashka"}})
        class Res:
            @staticmethod
            def json(body,status,headers):return body,status,headers
        class Context: req=Req();res=Res()
        with patch.dict("os.environ",{},clear=True):
            self.assertEqual(function.main(Context())[1],503)
        auth=[]
        fail_auth=None
        def fake_transport(endpoint,project,headers,deadline=None):
            auth.append(headers)
            if "X-Appwrite-JWT" in headers:
                def account(method,path,body):
                    if fail_auth is not None:raise HTTPFailure(fail_auth)
                    return {"$id":"verified-user","email":"example.invalid"}
                return account
            return self.rest
        env={"LEDGER_SEGMENTED_PREVIEW_ENABLED":"isolated-qualification-only",
             "APPWRITE_FUNCTION_API_ENDPOINT":"https://test.cloud.appwrite.io/v1",
             "APPWRITE_FUNCTION_PROJECT_ID":"synthetic","LEDGER_SEGMENTED_NAMESPACE_SECRET":"a"*64,
             "LEDGER_SEGMENTED_ISOLATED_DATABASE":"ledger-v4-qualification-test"}
        with patch.dict("os.environ",env,clear=True),patch.object(function,"transport",fake_transport):
            self.assertEqual(function.main(Context())[1],200)
            self.assertEqual(auth,[{"X-Appwrite-JWT":"session-test"},{"X-Appwrite-Key":"ephemeral-test"}])
            for status,expected in ((401,401),(403,401),(429,503),(503,503)):
                auth.clear();fail_auth=status
                self.assertEqual(function.main(Context())[1],expected)
                self.assertEqual(auth,[{"X-Appwrite-JWT":"session-test"}])
            fail_auth=None
            Context.req.body_text=json.dumps({"operation":"head","request":{"book":"romashka","owner":"forged"}})
            self.assertEqual(function.main(Context())[1],403)


if __name__=="__main__":unittest.main()
