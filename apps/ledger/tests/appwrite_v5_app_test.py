#!/usr/bin/env python3
"""Actual shipped Lua adapter -> authenticated Function -> typed REST mock."""
import hashlib
import datetime
import time
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from unittest.mock import patch

from appwrite_normalized_test import APP, ACCOUNT, FakeREST, sample
from store import canonical,digest
import main as function

ROOT=APP.parents[1]
def run(demo=False):
    lua=shutil.which("lua5.4") or shutil.which("lua") or shutil.which("texlua")
    if not lua:raise RuntimeError("Lua 5.4 or newer required")
    fixture=sample();rest=FakeREST();auth=[];commands=[];drop=False
    account=dict(ACCOUNT)
    if demo:
        now=time.time()
        account["$createdAt"]=datetime.datetime.fromtimestamp(now-30,datetime.timezone.utc).isoformat()
        rest.row_created_at=datetime.datetime.fromtimestamp(now-10,datetime.timezone.utc).isoformat()
    def fake_transport(endpoint,project,headers,deadline):
        auth.append(headers.copy())
        if "X-Appwrite-JWT" in headers:
            assert headers=={"X-Appwrite-JWT":"synthetic-session"}
            return lambda method,path,body:dict(account)
        assert headers=={"X-Appwrite-Key":"synthetic-dynamic"}
        if not demo:return rest
        return lambda method,path,body:rest(method,path.replace("/tablesdb/"+function.OWNER_QA_DATABASE+"/","/tablesdb/ledger-normalized-test/",1),body)
    class Res:
        @staticmethod
        def json(body,status,headers):return body,status,headers
    with tempfile.TemporaryDirectory() as tmp:
        tmp=Path(tmp);enabled=tmp/"enabled";disabled=tmp/"disabled";enabled.mkdir();disabled.mkdir()
        (enabled/"appwrite-v5.json").write_text(json.dumps({"project_id":"fixture-project","enabled":True,"signup":True,"function_id":"ledger-v5","reviewed_example":"ru-2026"}))
        (disabled/"appwrite-v5.json").write_text('{"enabled":false}')
        for file,name in (("schema.json","appwrite-v5-schema.json"),("client.lua","appwrite-v5-client.lua")):
            shutil.copyfile(APP/"appwrite/normalized"/file,enabled/name)
        (tmp/"reviewed-example.json").write_bytes(canonical(fixture))
        proc=subprocess.Popen([lua,str(APP/"tests/appwrite_v5_app_test.lua"),str(enabled),str(disabled),str(ROOT),"demo" if demo else "ordinary"],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
        env={"LEDGER_V5_PREVIEW_ENABLED":"isolated-qualification-only",
             "APPWRITE_FUNCTION_API_ENDPOINT":"https://fra.cloud.appwrite.io/v1","APPWRITE_FUNCTION_PROJECT_ID":"synthetic",
             "LEDGER_V5_ISOLATED_DATABASE":"ledger-normalized-test","LEDGER_V5_REVIEWED_SEED_SHA":digest(fixture),
             "LEDGER_V5_REVIEWED_EXAMPLE_CONFIG":"ru-2026"}
        if demo:
            env.pop("LEDGER_V5_PREVIEW_ENABLED");env.pop("LEDGER_V5_ISOLATED_DATABASE")
            env.update({"LEDGER_V5_OWNER_QA_ENABLED":"owner-internal-qa-only",
                        "LEDGER_V5_OWNER_QA_DATABASE":function.OWNER_QA_DATABASE,
                        "LEDGER_V5_OWNER_QA_USERS":account["$id"],
                        "LEDGER_V5_OWNER_QA_DEMO_USERS":account["$id"],
                        "APPWRITE_FUNCTION_API_ENDPOINT":function.OWNER_QA_ENDPOINT,
                        "APPWRITE_FUNCTION_PROJECT_ID":function.OWNER_QA_PROJECT})
        with patch.dict(os.environ,env,clear=True),patch.object(function,"transport",fake_transport),patch.object(function,"__file__",str(tmp/"main.py")):
            for line in proc.stdout:
                req=json.loads(line)
                if req.get("done"):break
                if "sha" in req:reply={"digest":hashlib.sha256(req["sha"].encode()).hexdigest()}
                elif req.get("drop"):drop=True;reply={}
                else:
                    method,path=req["method"],req["path"];body=json.loads(req["body"])if "body" in req else None
                    if path=="/functions/ledger-v5/executions":
                        assert method=="POST" and set(body)=={"async","method","body"} and body["async"] is False
                        op=json.loads(body["body"]);commands.append(op)
                        class Req:
                            headers={"x-appwrite-user-jwt":"synthetic-session","x-appwrite-key":"synthetic-dynamic"}
                            body_text=body["body"]
                        class Context:req=Req();res=Res()
                        response,code,_=function.main(Context())
                        execution={"status":"completed","responseStatusCode":code,"responseBody":json.dumps(response,ensure_ascii=False)}
                        reply={"code":201,"raw":json.dumps(execution,ensure_ascii=False)}
                        if drop and op["o"] in ("save","demo_save"):assert code==200;drop=False;reply={"drop":True}
                    elif path=="/account" and method=="GET":reply={"code":200,"raw":json.dumps(account)}
                    elif path in ("/account","/account/sessions/email","/account/sessions/current"):
                        reply={"code":204,"raw":""}
                    else:raise AssertionError("Unexpected client path "+path)
                proc.stdin.write(json.dumps(reply,ensure_ascii=False)+"\n");proc.stdin.flush()
        proc.stdin.close();assert proc.wait(timeout=10)==0
    saves=[x for x in commands if x["o"]==("demo_save" if demo else "save")]
    assert len(saves)==2 and saves[0]==saves[1]
    assert len([r for (table,_),r in rest.rows.items() if table=="books"])==(1 if demo else 5)
    assert len([r for (table,_),r in rest.rows.items() if table=="n_revisions"])==(2 if demo else 6)
    if demo:
        assert sum(x["o"]=="demo_open" for x in commands)==2
        assert sum(x["o"]=="seed" for x in commands)==0
        print("V5 app demo adapter: one private editable sandbox, exact lost-response retry, fresh reopen and logout; ordinary book denied.")
    else:
        assert sum(x["o"]=="example" for x in commands)==1
        print("V5 app adapter: four eligible profile opens and NZ off-shore refusal, reviewed Romashka, exact lost-response retry, no-op, logout; no direct client TablesDB calls.")

def run_deletion():
    lua=shutil.which("lua5.4") or shutil.which("lua") or shutil.which("texlua")
    if not lua:raise RuntimeError("Lua 5.4 or newer required")
    with tempfile.TemporaryDirectory() as work:
        share=Path(work)
        for file,name in (("schema.json","appwrite-v5-schema.json"),("client.lua","appwrite-v5-client.lua")):
            shutil.copyfile(APP/"appwrite/normalized"/file,share/name)
        subprocess.run([lua,str(APP/"tests/appwrite_v5_deletion_test.lua"),str(share),str(ROOT)],check=True)


if __name__=="__main__":
    run()
    run(demo=True)
    run_deletion()
