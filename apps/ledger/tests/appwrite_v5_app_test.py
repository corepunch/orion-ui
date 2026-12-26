#!/usr/bin/env python3
"""Actual shipped Lua adapter -> authenticated Function -> typed REST mock."""
import hashlib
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
def run():
    lua=shutil.which("lua5.4") or shutil.which("texlua")
    if not lua:raise RuntimeError("Lua 5.4 required")
    fixture=sample();rest=FakeREST();auth=[];commands=[];drop=False
    def fake_transport(endpoint,project,headers,deadline):
        auth.append(headers.copy())
        if "X-Appwrite-JWT" in headers:
            assert headers=={"X-Appwrite-JWT":"synthetic-session"}
            return lambda method,path,body:dict(ACCOUNT)
        assert headers=={"X-Appwrite-Key":"synthetic-dynamic"}
        return rest
    class Res:
        @staticmethod
        def json(body,status,headers):return body,status,headers
    with tempfile.TemporaryDirectory() as tmp:
        tmp=Path(tmp);enabled=tmp/"enabled";disabled=tmp/"disabled";enabled.mkdir();disabled.mkdir()
        (enabled/"appwrite-v5.json").write_text(json.dumps({"enabled":True,"function_id":"ledger-v5","reviewed_example":"ru-2026"}))
        (disabled/"appwrite-v5.json").write_text('{"enabled":false}')
        for file,name in (("schema.json","appwrite-v5-schema.json"),("client.lua","appwrite-v5-client.lua")):
            shutil.copyfile(APP/"appwrite/normalized"/file,enabled/name)
        (tmp/"reviewed-example.json").write_bytes(canonical(fixture))
        proc=subprocess.Popen([lua,str(APP/"tests/appwrite_v5_app_test.lua"),str(enabled),str(disabled),str(ROOT)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
        env={"LEDGER_V5_PREVIEW_ENABLED":"isolated-qualification-only",
             "APPWRITE_FUNCTION_API_ENDPOINT":"https://fra.cloud.appwrite.io/v1","APPWRITE_FUNCTION_PROJECT_ID":"synthetic",
             "LEDGER_V5_ISOLATED_DATABASE":"ledger-normalized-test","LEDGER_V5_REVIEWED_SEED_SHA":digest(fixture),
             "LEDGER_V5_REVIEWED_EXAMPLE_CONFIG":"ru-2026"}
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
                        if drop and op["o"]=="save":assert code==200;drop=False;reply={"drop":True}
                    elif path=="/account" and method=="GET":reply={"code":200,"raw":json.dumps(ACCOUNT)}
                    elif path in ("/account","/account/sessions/email","/account/sessions/current"):
                        reply={"code":204,"raw":""}
                    else:raise AssertionError("Unexpected client path "+path)
                proc.stdin.write(json.dumps(reply,ensure_ascii=False)+"\n");proc.stdin.flush()
        proc.stdin.close();assert proc.wait(timeout=10)==0
    saves=[x for x in commands if x["o"]=="save"]
    assert len(saves)==2 and saves[0]==saves[1]
    assert len([r for (table,_),r in rest.rows.items() if table=="books"])==6
    assert len([r for (table,_),r in rest.rows.items() if table=="n_revisions"])==7
    assert sum(x["o"]=="example" for x in commands)==1
    print("V5 app adapter: five clean profile opens, reviewed Romashka, exact lost-response retry, no-op, logout; no direct client TablesDB calls.")

if __name__=="__main__":run()
