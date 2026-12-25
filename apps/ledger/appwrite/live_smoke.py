#!/usr/bin/env python3
"""Exercise the real account API with generated synthetic users; administrative key only for cleanup.
This electrical smoke uses generated test records. Run native_smoke.py for the real, bundled demo books."""
import argparse, json, secrets, subprocess, sys, tempfile, uuid
from pathlib import Path
import urllib.request
from provision import ROOT, api_key
from seed_examples import NoRedirect
sys.path.insert(0,str(ROOT/"share"))
from reference_client import Appwrite, Books, ApiFailure, Failure, DB, ENDPOINT, PROJECT, as_xml, parse_xml, model, q
def smoke(env,admin_users=False,checker=None):
    key=api_key(env);opener=urllib.request.build_opener(NoRedirect(),urllib.request.ProxyHandler({}))
    def cleanup(path):
        req=urllib.request.Request(ENDPOINT+path,method="DELETE",headers={"X-Appwrite-Project":PROJECT,"X-Appwrite-Key":key})
        with opener.open(req,timeout=30):pass
    rows=[];users=[];clients=[];logins=[]
    class Tracked(Appwrite):
        def create(self,t,k,data,permissions):
            result=super().create(t,k,data,permissions); rows.append(self.rows(t)+"/"+k);return result
    try:
        for i in range(2):
            api=Tracked();mail="ledger-qa-"+uuid.uuid4().hex+"@example.com";pw=secrets.token_urlsafe(34)
            payload={"userId":"unique()","email":mail,"password":pw}
            if admin_users:
                request=urllib.request.Request(ENDPOINT+"/users",method="POST",data=json.dumps(payload).encode(),
                    headers={"X-Appwrite-Project":PROJECT,"X-Appwrite-Key":key,"Content-Type":"application/json"})
                with opener.open(request,timeout=30) as reply:user=json.load(reply)["$id"]
            elif checker:
                with tempfile.TemporaryDirectory() as home:
                    created=subprocess.run([str(checker.resolve()),"--cloud-native-signup"],input=mail+"\n"+pw+"\n",
                        cwd=ROOT.parents[1],env={"PATH":"/no-external-programs","HOME":home},text=True,capture_output=True,timeout=140)
                    if created.returncode:raise Failure("Native signup: "+created.stderr[-400:])
                    assert not list(Path(home).rglob("infobase.xml"))
                user=api.login(mail,pw,False);api.logout()
            else:user=api.request("POST","/account",payload)["$id"]
            users.append(user);logins.append((mail,pw))
            assert api.login(mail,pw,False)==user;clients.append(api)
        a,b=clients;x,y=users
        assert a.namespace and b.namespace and a.namespace!=b.namespace
        def denied(f):
            try:f()
            except ApiFailure as e:
                if e.status in (401,403,404):return
                raise
            raise Failure("Expected access denial.")
        public=Appwrite()
        denied(lambda:public.request("POST","/functions/ledger-namespace/executions",{"async":False,"method":"POST"}))
        print("Unrelated users have distinct private namespaces; guest execution denied.",flush=True)
        for cfg in ("ru-2003","de-2003"):
            demo=Books(a,x,cfg,"new").example()
            assert demo==(ROOT/"share"/"configurations"/cfg/"demo.xml").read_bytes()
            denied(lambda:public.get("example_templates",cfg))
            print(cfg,"template verified through an end-user session; guest denied",flush=True)
        book=Books(a,x,"ru-2003","private");book.load();stale=Books(a,x,"ru-2003","private");stale.load()
        data=as_xml({"orion-version":"8"},{"organizations":[{"id":1,"name":"Fictional test book"}],"entries":[{"id":1,"amount_minor":9007199254740993}]})
        book.save(data)
        returned=Books(a,x,"ru-2003","private").load();assert parse_xml(returned,model())==parse_xml(data,model())
        saved=book.rev_id(1);denied(lambda:b.get("book_revisions",saved));denied(lambda:public.get("book_revisions",saved))
        sample=rows[0];denied(lambda:b.request("GET",sample));denied(lambda:public.request("GET",sample))
        try:stale.save(data)
        except Failure as e:
            if "newer revision" not in str(e):raise
        else: raise Failure("Stale writer unexpectedly succeeded.")
        assert Books(b,y,"ru-2003","private").head()==(0,None)
        if checker:
            with tempfile.TemporaryDirectory() as home:
                for opt,cred in zip(("--cloud-private-owner","--cloud-private-unrelated"),logins):
                    proc=subprocess.run([str(checker.resolve()),opt,"private"],input="\n".join(cred)+"\n",
                        cwd=ROOT.parents[1],env={"PATH":"/no-external-programs","HOME":home},text=True,capture_output=True,timeout=320)
                    if proc.returncode:raise Failure("Native precision/privacy check failed: "+proc.stderr[-500:])
                assert not list(Path(home).rglob("infobase.xml"))
            _,native_rows=parse_xml(Books(a,x,"ru-2003","private").load(),model())
            assert native_rows["entries"][0]["amount_minor"]==-9007199254740995
            print("Native signed-int64 read/write and same-name isolated book verified across two independent user sessions.",flush=True)
        print("Exact int64, owner-only reads, revision conflict, account isolation: passed.",flush=True)
    finally:
        bad=[]
        # Include the optional native writer's rows, which the reference client did not stage.
        if checker:
            for api,uid in zip(clients,users):
                for table in ("book_revisions","entries","organizations"):
                    for r in api.find(table,[q("limit",values=[100])]):
                        if r.get("$permissions")!=[f'read("user:{uid}")']:raise Failure("Refusing to clean unexpected row ACL.")
                        path=api.rows(table)+"/"+r["$id"]
                        if path not in rows:rows.append(path)
        for api in clients:
            try:api.logout()
            except Failure:pass
        for path in reversed(rows):
            try:cleanup(path)
            except Exception:bad.append(path)
        for u in users:
            try:cleanup("/users/"+u)
            except Exception:bad.append("synthetic user")
        if bad: raise Failure(f"Cleanup of {len(bad)} synthetic resources failed.")
        print("Removed all tracked QA records and accounts.",flush=True)
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("--env-file",required=True);p.add_argument("--admin-users",action="store_true",help="Use operator setup for test accounts rather than exercising public signup.");p.add_argument("--checker",type=Path);args=p.parse_args()
    smoke(args.env_file,args.admin_users,args.checker)
