#!/usr/bin/env python3
"""Exercise the same account/open/create/save path used by the native dialog for both demos."""
import argparse, json, os, secrets, subprocess, sys, tempfile, uuid
from pathlib import Path
import urllib.request
from datetime import datetime, timezone, timedelta
from provision import ROOT,api_key
from seed_examples import NoRedirect
sys.path.insert(0,str(ROOT/"share"))
from provision import synthetic_fixture_v8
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
            for config in (() if args.only_import else ("ru-2026","de-2026")):
                dest=Path(home)/(config+".xml");recovery=Path(home)/(config+"-explicit-offline-copy.xml")
                cmds=[["--cloud-fixture",config,str(dest)],["--cloud-create",config,"Fictional teaching book"],["--cloud-open",config,"Fictional teaching book",str(recovery)],["--offline-recover",config,str(recovery)]]
                outputs=[];at_create=None;start=datetime.now(timezone.utc)-timedelta(seconds=2)
                for command in cmds:
                    proc=subprocess.run([str(args.checker.resolve()),*command],input=(email+"\n"+pw+"\n") if command[0] in ("--cloud-create","--cloud-open") else "",text=True,capture_output=True,timeout=1000,
                                        cwd=ROOT.parents[1],env={"PATH":"/no-external-programs","HOME":home,"LANG":"C"})
                    if proc.returncode:raise RuntimeError(f"Native {command[0]} failed: "+proc.stderr[-1500:])
                    outputs.append(proc.stdout.strip())
                    if command[0]=="--cloud-create":
                        at_create=parse_xml(Books(api,uid,config,"Fictional teaching book").load(),model())
                    print(config,command[0],"verified",flush=True)
                if len(set(outputs))!=1: raise RuntimeError("The native accounting reports differ.")
                book=Books(api,uid,config,"Fictional teaching book"); loaded=book.load()
                native=parse_xml(synthetic_fixture_v8(dest.read_bytes()),model());remote=parse_xml(loaded,model())
                assert parse_xml(recovery.read_bytes(),model())==remote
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
                print(f"{outputs[0]} | native fresh, cloud save, cloud reopen, explicit recovery export and offline reopen matched all 35 tables",flush=True)
            if not args.only_import:
                # A pre-existing synthetic private book under its ORIGINAL retired key,
                # not a copy reinterpreted under current tax rules. Only explicit archives are written.
                sys.path.insert(0,str(ROOT/"tests"))
                from retired_recovery_test import SAMPLE,verify_chart
                for code in ("ru-2003","de-2003"):
                    archive=Books(api,uid,code,"Private retired QA");archive.load();archive.save(SAMPLE)
                    oldhead=archive.head()
                    with tempfile.TemporaryDirectory() as external:
                        dest=Path(external)/"recovery"
                        def recover(cfg):
                            return subprocess.run([str(args.checker.resolve()),"--archive-cloud",cfg,"Private retired QA",str(dest)],
                                input=email+"\n"+pw+"\n",text=True,capture_output=True,timeout=420,
                                cwd=ROOT.parents[1],env={"PATH":"/no-external-programs","HOME":home})
                        wrong=recover(code.replace("2003","2026"));assert wrong.returncode and not dest.exists()
                        check=recover(code)
                        if check.returncode:raise RuntimeError("Retired private recovery failed: "+check.stderr[-600:])
                        assert parse_xml((dest/"infobase.xml").read_bytes(),model())==parse_xml(SAMPLE,model())
                        verify_chart(dest/"account-chart.xml",code)
                        assert recover(code).returncode and archive.head()==oldhead
                        assert Books(api,uid,code.replace("2003","2026"),"Private retired QA").head()==(0,None)
                print("Both old private identities exported, original base and private chart, unchanged revision; no current alias or overwrite.",flush=True)
            def native(args_,auth=True):
                proc=subprocess.run([str(args.checker.resolve()),*args_],input=(email+"\n"+pw+"\n") if auth else "",
                    text=True,capture_output=True,timeout=1000,cwd=ROOT.parents[1],
                    env={"PATH":"/no-external-programs","HOME":home,"LANG":"C"})
                if proc.returncode:raise RuntimeError("Native "+args_[0]+" failed: "+proc.stderr[-850:])
                return proc.stdout.strip()
            paths=[Path(home)/("1c-"+n+".xml") for n in ("local","cloud","reopen")]
            start=datetime.now(timezone.utc)-timedelta(seconds=2)
            local=native(["--1c-qa-local",str(paths[0])],False)
            assert native(["--1c-qa-cloud",str(paths[1])])==local
            b=Books(api,uid,"ru-2026","1C import verification");prior=b.head()
            native(["--cloud-not-found","ru-2026","Wrong book"]);native(["--cloud-not-found","de-2026","1C import verification"])
            assert prior==b.head() and Books(api,uid,"ru-2026","Wrong book").head()==(0,None)
            assert Books(api,uid,"de-2026","1C import verification").head()==(0,None)
            native(["--1c-qa-reopen",str(paths[2])])
            snapshots=[parse_xml(synthetic_fixture_v8(paths[0].read_bytes()),model())]+[parse_xml(p.read_bytes(),model()) for p in paths[1:]]
            assert snapshots[1]==snapshots[2]  # exact historical timestamps and every typed field
            for snap in snapshots[:2]:
                for row in snap[1]["posting_revisions"]+snap[1]["period_closures"]:
                    ts=datetime.fromisoformat(row.pop("recorded_utc").replace("Z","+00:00"))
                    assert start<=ts<=datetime.now(timezone.utc)+timedelta(seconds=2)
            if snapshots[0]!=snapshots[1]:
                raise RuntimeError("1C local/cloud difference in: "+",".join(t for t in model() if snapshots[0][1][t]!=snapshots[1][1][t]))
            assert not list(Path(home).rglob("infobase.xml"))
            print(local+" | EnterpriseData and 1CD staging, repeats, invalid input, wrong name/config, full typed parity and fresh account reopen verified.",flush=True)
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
    p=argparse.ArgumentParser();p.add_argument("--env-file",required=True);p.add_argument("--checker",type=Path,required=True); p.add_argument("--only-import",action="store_true");run(p.parse_args())
