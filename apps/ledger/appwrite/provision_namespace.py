#!/usr/bin/env python3
"""Authenticated namespace function with zero resource scopes; no operator secret reaches clients."""
import argparse, json, os, re, secrets, shutil, tempfile, time
from pathlib import Path
import urllib.request
from provision import private_cli, api_key, ENDPOINT, PROJECT
from seed_examples import NoRedirect
F="ledger-namespace"; V="LEDGER_NAMESPACE_SECRET"

def setup(key,cli_bin,backup,deploy):
    with tempfile.TemporaryDirectory(prefix="ledger-function-") as work:
        work=Path(work);cli=private_cli(cli_bin,work,key)
        def fn(op,*args):return cli("functions",op,"--function-id",F,*args)
        try:f=fn("get")
        except RuntimeError as err:
            if "not found" not in str(err).lower() and "could not be found" not in str(err).lower():raise
            f=fn("create","--name","Ledger private book namespace","--runtime","node-22","--execute","users","--enabled","--entrypoint","main.js","--timeout","12")
        if f.get("execute")!=["users"] or f.get("scopes") or f.get("logging") or not f.get("enabled"):
            raise RuntimeError("Unexpected function access/scopes; refusing to deploy.")
        variables=[x for x in fn("list-variables")["variables"] if x.get("key")==V]
        if len(variables)>1 or (variables and not variables[0].get("secret")):raise RuntimeError("Unsafe namespace variable; refusing to continue.")
        if not variables:
            if backup.exists():
                if backup.is_symlink() or backup.stat().st_mode & 0o077:raise RuntimeError("Expected private operator secret file mode 0600.")
                secret=backup.read_text().strip()
            else:
                secret=secrets.token_hex(32)
                fd=os.open(backup,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
                with os.fdopen(fd,"w") as out:out.write(secret+"\n")
            if not re.fullmatch(r"[a-f0-9]{64}",secret):raise RuntimeError("Invalid namespace secret.")
            # CLI values would appear in process argv; use official REST for this one secret-bearing step.
            request=urllib.request.Request(ENDPOINT+f"/functions/{F}/variables",
                data=json.dumps({"variableId":"namespace-v1","key":V,"value":secret,"secret":True}).encode(),
                headers={"X-Appwrite-Project":PROJECT,"X-Appwrite-Key":key,"Content-Type":"application/json"},method="POST")
            opener=urllib.request.build_opener(NoRedirect(),urllib.request.ProxyHandler({}))
            with opener.open(request,timeout=30) as reply:
                if reply.status!=201:raise RuntimeError("Failed to create private function variable.")
        existing=f.get("liveDeploymentId") or f.get("deploymentId") or f.get("deployment")
        if existing and not deploy:
            d=fn("get-deployment","--deployment-id",existing)
        else:
            src=Path(__file__).with_name("namespace"); dest=work/"code";dest.mkdir()
            for name in ("package.json","main.js"):shutil.copyfile(src/name,dest/name)
            d=fn("create-deployment","--code","code","--entrypoint","main.js","--activate")
        for _ in range(90):
            if d.get("status")=="ready":print("Verified ready authenticated namespace function, zero scopes, deployment",d["$id"]);return
            if d.get("status") in ("failed","canceled"):raise RuntimeError("Namespace deployment build failed.")
            time.sleep(2);d=fn("get-deployment","--deployment-id",d["$id"])
        raise RuntimeError("Namespace deployment still building.")
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("--env-file",type=Path,required=True);p.add_argument("--cli",default="appwrite");p.add_argument("--deploy",action="store_true");args=p.parse_args()
    binary=shutil.which(args.cli)
    if not binary:p.error("Official Appwrite CLI not installed.")
    setup(api_key(args.env_file),binary,args.env_file.with_name(".env.namespace"),args.deploy)
