#!/usr/bin/env python3
"""Opt-in real Appwrite isolated archive smoke. Only generated QA database/users.

The shipping Lua provider performs every real book revision/row operation.
A narrow JSON-RPC test bridge maps its fixed production DB path to a fresh,
independently provisioned QA database. No credentials enter Lua, files or logs.
The native C XML codec/renderer is tested separately by the native UI suite.
"""
import argparse
import hashlib
import os
import shutil
import json
from pathlib import Path
import re
import secrets
import subprocess
import sys
import time
import urllib.error
import urllib.request
import uuid
from provision import ROOT, ENDPOINT, PROJECT, PERMS, api_key, tables
from reference_client import Appwrite, Books, ApiFailure, Failure, NoRedirect, model, parse_xml

BASE=("organizations","documents","posting_revisions","book_revisions")
ARCHIVE=("issued_originals","issued_original_chunks")
ALL=BASE+ARCHIVE
SOURCE=ROOT.parents[1]
def specs_test():
    v2,v3=tables(2),tables(3)
    assert all(v3[t]==spec for t,spec in v2.items()) and set(v3)-set(v2)==set(ARCHIVE)
    return {t:v3[t] for t in ALL}

def run(env,lua):
    token=uuid.uuid4().hex[:16]
    db="qa-original-"+token
    dbpath="/tablesdb/"+db
    # Explicit, independently generated identities and names make cleanup safe
    # even after a lost response. No enumeration of existing users/databases.
    users={role:("qa-orig-"+token+"-"+suffix,"ledger-qa-"+token+"-"+suffix+"@example.com",secrets.token_urlsafe(34))
           for role,suffix in (("owner","a"),("unrelated","b"))}
    assert db!="ledger" and len(db)<=36
    key=api_key(env);assert key,"Local operator key is unavailable"
    opener=urllib.request.build_opener(NoRedirect(),urllib.request.ProxyHandler({}))
    deadline=time.monotonic()+900
    def admin(method,path,body=None):
        # All mutating and reading routes are restricted to generated IDs.
        allowed=path=="/tablesdb" and method=="POST" and body.get("databaseId")==db
        allowed|=path=="/users" and method=="POST" and body.get("userId") in [u[0] for u in users.values()]
        allowed|=path==dbpath or path.startswith(dbpath+"/tables/") or path==dbpath+"/tables"
        allowed|=path in ["/users/"+u[0] for u in users.values()]
        assert allowed,"Refusing non-QA admin route"
        req=urllib.request.Request(ENDPOINT+path,method=method,data=json.dumps(body).encode() if body is not None else None,
            headers={"X-Appwrite-Project":PROJECT,"X-Appwrite-Key":key,"Content-Type":"application/json","Accept":"application/json"})
        try:
            with opener.open(req,timeout=30) as reply:
                raw=reply.read(8*1024*1024+1)
                if len(raw)>8*1024*1024:raise Failure("Oversized isolated test response.")
                return json.loads(raw) if raw else {}
        except urllib.error.HTTPError as e:
            try: reason=json.loads(e.read(4096)).get("type","request_error")
            except (ValueError,TypeError):reason="request_error"
            raise ApiFailure(e.code,reason if isinstance(reason,str) and re.fullmatch(r"[a-z0-9_]+",reason) else "request_error") from None
    def missing(call):
        try:return call()
        except ApiFailure as e:
            if e.status==404:return None
            raise
    schema=specs_test()
    def provision(name):
        assert name in ALL
        cols,indexes=schema[name];path=dbpath+"/tables/"+name
        assert missing(lambda:admin("GET",path)) is None
        admin("POST",dbpath+"/tables",{"tableId":name,"name":name,"columns":cols,"indexes":indexes,
              "permissions":PERMS,"rowSecurity":True,"enabled":True})
        end=time.monotonic()+120
        while True:
            result=admin("GET",path)
            assert result["$id"]==name and result["rowSecurity"] and result["enabled"] and result["$permissions"]==PERMS
            actual={c["key"]:c for c in result["columns"]};inds={i["key"]:i for i in result["indexes"]}
            assert set(actual)=={c["key"] for c in cols} and set(inds)=={i["key"] for i in indexes}
            for c in cols:
                a=actual[c["key"]]
                assert a["type"]==c["type"] and bool(a["required"])==c["required"] and ("size" not in c or a["size"]==c["size"])
            for i in indexes:
                a=inds[i["key"]]
                assert a["type"]==i["type"] and (a.get("columns") or a.get("attributes"))==i["attributes"] and a["orders"]==i["orders"]
            statuses=[a.get("status","available") for a in list(actual.values())+list(inds.values())]
            if all(x=="available" for x in statuses):break
            assert time.monotonic()<end and all(x in ("available","processing","pending") for x in statuses),"QA table not available"
            time.sleep(2)
        print("Verified isolated table",name,flush=True)
    class Isolated(Appwrite):
        def rows(self,table):
            assert table in ALL
            return dbpath+"/tables/"+table+"/rows"
    clients={};roles={};completed=False;proc=None;db_attempted=False;user_attempted=[]
    def count(table):return int(admin("GET",dbpath+"/tables/"+table+"/rows")["total"])
    def deny(call):
        try:call()
        except ApiFailure as e:
            if e.status in (401,403,404):return
            raise
        raise Failure("Expected scoped permission denial.")
    def owner_client(role):
        val=[c for k,c in clients.items() if roles[k]==role and c.authenticated]
        assert val
        return val[-1]
    def bridge(req):
        nonlocal completed
        kind,*args=req
        assert time.monotonic()<deadline,"Bounded QA deadline"
        if kind=="new":
            role=args[0];assert role in users
            tag=uuid.uuid4().hex;clients[tag]=Isolated();roles[tag]=role;return tag
        if kind=="sha":return hashlib.sha256(bytes.fromhex(args[0])).hexdigest()
        if kind=="random":return uuid.uuid4().hex
        if kind=="wait":
            assert 0<args[0]<=121;time.sleep(args[0]);return True
        if kind=="http":
            tag,method,path,body=args;c=clients[tag];role=roles[tag]
            payload=json.loads(body) if body else None
            if path=="/account/sessions/email" and method=="POST":
                _,email,pw=users[role];payload={"email":email,"password":pw}
            if path.startswith("/tablesdb/ledger/tables/"):
                table=path.split("/")[4];assert table in ALL
                path=path.replace("/tablesdb/ledger/",dbpath+"/",1)
            else:
                assert (path,method) in (("/account/sessions/email","POST"),("/account","GET"),
                    ("/functions/ledger-namespace/executions","POST"),("/account/sessions/current","DELETE"))
            try:
                ans=c.request(method,path,payload)
                if path=="/account":assert ans["$id"]==users[role][0]
                if path=="/functions/ledger-namespace/executions":
                    assert ans["status"]=="completed" and ans["responseStatusCode"]==200
                    c.namespace=json.loads(ans["responseBody"])["namespace"];c.authenticated=True
                return [200,json.dumps(ans,separators=(",",":"),ensure_ascii=False),0]
            except ApiFailure as e:return [e.status,"{}",0]
        if kind=="revisions":return count("book_revisions")
        if kind=="archive_rows":return sum(count(t) for t in ARCHIVE)
        if kind=="provision_archive":
            for t in ARCHIVE:provision(t)
            return True
        if kind=="acl_proof":
            owner=owner_client("owner");other=owner_client("unrelated");guest=Isolated()
            assert owner.namespace!=other.namespace
            for t in ARCHIVE+("book_revisions",):
                result=admin("GET",dbpath+"/tables/"+t+"/rows")
                assert result["rows"]
                for r in result["rows"]:
                    assert r["$permissions"]==['read("user:'+users["owner"][0]+'")']
                    path=owner.rows(t)+"/"+r["$id"]
                    deny(lambda:other.request("GET",path));deny(lambda:guest.request("GET",path))
                    changed={"data":"V1hZWg=="} if t=="issued_original_chunks" else {"form_id":1} if t=="issued_originals" else {"revision":99999}
                    deny(lambda:owner.request("PATCH",path,{"data":changed}));deny(lambda:owner.request("DELETE",path))
            print("Owner-only row ACL, unrelated and guest read denial, owner update/delete denial verified.",flush=True)
            return True
        if kind=="reference_recovery":
            owner=owner_client("owner");book=Books(owner,users["owner"][0],"de-2026","Original QA",allow_issued=True)
            metadata,recovered=parse_xml(book.load(),model(3))
            assert metadata["orion-version"]=="10" and recovered["organizations"][0]["name"]=="Master edit"
            assert [r["data"] for r in recovered["issued_original_chunks"]]==["QUJDRA==","RUZHSA=="]
            print("Independent reference client recovered both exact originals from real v3 segments.",flush=True)
            return True
        if kind=="complete":completed=True;return True
        raise Failure("Unknown test operation.")
    cleanup_fail=[]
    try:
        assert missing(lambda:admin("GET",dbpath)) is None
        db_attempted=True
        created=admin("POST","/tablesdb",{"databaseId":db,"name":db,"enabled":True})
        assert created["$id"]==db and created["name"]==db
        for t in BASE:provision(t)
        for u,email,pw in users.values():
            assert missing(lambda u=u:admin("GET","/users/"+u)) is None
            user_attempted.append((u,email))
            result=admin("POST","/users",{"userId":u,"email":email,"password":pw,"name":"Synthetic archive QA"})
            assert result["$id"]==u and result["email"]==email
        # The child receives only source paths. RPC passes the synthetic
        # user-auth HTTP result and no service key or login secret.
        binary=shutil.which(lua);assert binary,"Lua interpreter unavailable"
        proc=subprocess.Popen([binary,str(ROOT/"appwrite"/"issued_original_smoke.lua"),str(SOURCE)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,encoding="utf-8",cwd=SOURCE,env={"PATH":os.environ.get("PATH",""),"LANG":"C.UTF-8"})
        for line in proc.stdout:
            request=json.loads(line)
            try:reply=[True,bridge(request)]
            except Exception as e:
                reply=[False,str(e)[:200] if isinstance(e,(Failure,ApiFailure)) else type(e).__name__]
            proc.stdin.write(json.dumps(reply,separators=(",",":"))+"\n");proc.stdin.flush()
        if proc.wait(timeout=10)!=0 or not completed:
            error=proc.stderr.read(700).strip()
            raise Failure("Shipping provider isolated QA did not finish: "+error[-500:])
        print("Real isolated issued-original v2 compatibility, v3 append and recovery passed.",flush=True)
    finally:
        if proc and proc.poll() is None:proc.terminate();proc.wait(timeout=10)
        for c in clients.values():
            try:
                if c.authenticated:c.logout()
            except Exception:pass
        for uid,email in user_attempted:
            try:
                result=missing(lambda uid=uid:admin("GET","/users/"+uid))
                if result:
                    assert result["$id"]==uid and result["email"]==email
                    admin("DELETE","/users/"+uid)
                assert missing(lambda uid=uid:admin("GET","/users/"+uid)) is None
            except Exception:cleanup_fail.append(uid)
        if db_attempted:
            try:
                result=missing(lambda:admin("GET",dbpath))
                if result:
                    assert result["$id"]==db and result["name"]==db
                    admin("DELETE",dbpath)
                assert missing(lambda:admin("GET",dbpath)) is None
            except Exception:cleanup_fail.append(db)
        if cleanup_fail:raise Failure("Isolated cleanup not confirmed for generated IDs: "+",".join(cleanup_fail))
        print("Exact generated QA database and users removed and absence verified; production ledger untouched.",flush=True)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--env-file")
    parser.add_argument("--lua",default="lua")
    parser.add_argument("--execute-isolated",action="store_true",help="explicitly create only disposable synthetic QA resources")
    args=parser.parse_args()
    if not args.execute_isolated:
        print("Dry run: unique QA database, two generated users, exact isolated tables:",[(k,len(v[0])) for k,v in specs_test().items()]);return
    if not args.env_file:parser.error("--env-file required for the local operator; key is never printed")
    run(args.env_file,args.lua)
if __name__=="__main__":
    try:main()
    except Exception as e:
        print("Isolated QA failed:",str(e)[:240] if isinstance(e,Failure) else type(e).__name__,file=sys.stderr);sys.exit(1)
