#!/usr/bin/env python3
"""Exercise the same account/open/create/save path used by the native dialog for both demos."""
import argparse, json, os, secrets, subprocess, sys, tempfile, uuid
from pathlib import Path
import urllib.request
from datetime import datetime, timezone, timedelta
from provision import ROOT,api_key
from seed_examples import NoRedirect
sys.path.insert(0,str(ROOT/"share"))
from reference_client import Appwrite, Books, ENDPOINT,PROJECT,META,model,parse_xml,q
def run(args):
    api=Appwrite();email="ledger-native-qa-"+uuid.uuid4().hex+"@example.com";pw=secrets.token_urlsafe(34); key=api_key(args.env_file)
    opener=urllib.request.build_opener(NoRedirect(),urllib.request.ProxyHandler({}))
    def cleanup(path):
        req=urllib.request.Request(ENDPOINT+path,method="DELETE",headers={"X-Appwrite-Project":PROJECT,"X-Appwrite-Key":key})
        with opener.open(req,timeout=30):pass
    # Native parity does not exercise signup (the standalone user smoke does). Set up this
    # one disposable user with operator authority to avoid exhausting the public signup quota.
    setup=urllib.request.Request(ENDPOINT+"/users",method="POST",
        headers={"X-Appwrite-Project":PROJECT,"X-Appwrite-Key":key,"Content-Type":"application/json"},
        data=json.dumps({"userId":"unique()","email":email,"password":pw}).encode())
    with opener.open(setup,timeout=30) as reply:uid=json.load(reply)["$id"]
    try:
        assert api.login(email,pw,False)==uid
        with tempfile.TemporaryDirectory() as home:
            for config in ("ru-2003","de-2003"):
                dest=Path(home)/(config+".xml")
                cmds=[["--cloud-fixture",config,str(dest)],["--cloud-create",config,"Fictional teaching book"],["--cloud-open",config,"Fictional teaching book"]]
                outputs=[];at_create=None;start=datetime.now(timezone.utc)-timedelta(seconds=2)
                for command in cmds:
                    proc=subprocess.run([str(args.checker.resolve()),*command],input=(email+"\n"+pw+"\n") if command!=cmds[0] else "",text=True,capture_output=True,timeout=1000,
                                        cwd=ROOT.parents[1],env={"PATH":"/no-external-programs","HOME":home,"LANG":"C"})
                    if proc.returncode:raise RuntimeError(f"Native {command[0]} failed: "+proc.stderr[-1500:])
                    outputs.append(proc.stdout.strip())
                    if command[0]=="--cloud-create":
                        at_create=parse_xml(Books(api,uid,config,"Fictional teaching book").load(),model())
                    print(config,command[0],"verified",flush=True)
                if len(set(outputs))!=1: raise RuntimeError("The native accounting reports differ.")
                book=Books(api,uid,config,"Fictional teaching book"); loaded=book.load()
                native=parse_xml(dest.read_bytes(),model());remote=parse_xml(loaded,model())
                assert remote==at_create  # Including verbatim native UTC audit timestamps after a fresh login.
                # Independent real postings have different wall-clock times. Validate (never change)
                # the audit timestamp in both runs, then compare every remaining native field.
                for local,actual in zip(native[1]["posting_revisions"],remote[1]["posting_revisions"]):
                    for row in (local,actual):
                        ts=datetime.fromisoformat(row.pop("recorded_utc").replace("Z","+00:00"))
                        assert start<=ts<=datetime.now(timezone.utc)+timedelta(seconds=2)
                if native!=remote:
                    raise RuntimeError("Independent native postings differ in "+",".join(t for t in native[1] if native[1][t]!=remote[1][t]))
                assert sum(len(v) for v in native[1].values())>100
                assert not list(Path(home).rglob("infobase.xml"))
                print(f"{outputs[0]} | native fresh, cloud save and cloud reopen matched all 35 tables",flush=True)
    finally:
        # Use the synthetic client's restricted row listing: cleanup cannot discover any other user's business data.
        for table in [META,*model()]:
            while True:
                batch=api.find(table,[q("limit",values=[100])])
                if not batch:break
                for row in batch:
                    if row.get("$permissions")!=[f'read("user:{uid}")']: raise RuntimeError("Unexpected ACL; aborting QA cleanup")
                    cleanup(api.rows(table)+"/"+row["$id"])
        api.logout();cleanup("/users/"+uid)
        print("Removed native test account and all its rows.",flush=True)
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("--env-file",required=True);p.add_argument("--checker",type=Path,required=True); run(p.parse_args())
