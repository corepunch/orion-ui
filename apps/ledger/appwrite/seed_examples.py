#!/usr/bin/env python3
"""Publish only the two immutable, bundled, fictional teaching fixtures. Never read a user book."""
import hashlib, json, sys
from pathlib import Path
import urllib.request, urllib.error
from provision import ROOT, ENDPOINT, PROJECT, DB, api_key

def run(env):
    key=api_key(env);opener=urllib.request.build_opener(urllib.request.ProxyHandler({}),NoRedirect())
    def req(method,path,body=None):
        data=json.dumps(body).encode() if body else None
        request=urllib.request.Request(ENDPOINT+path,data,headers={"X-Appwrite-Project":PROJECT,"X-Appwrite-Key":key,"Content-Type":"application/json"},method=method)
        with opener.open(request,timeout=30) as reply:return json.load(reply)
    base=f"/tablesdb/{DB}/tables/example_templates/rows"
    for cfg in ("ru-2003","de-2003"):
        data=(ROOT/"share"/"configurations"/cfg/"demo.xml").read_bytes()
        source=data.decode("utf-8"); sha=hashlib.sha256(data).hexdigest()
        try:row=req("GET",base+"/"+cfg)
        except urllib.error.HTTPError as error:
            if error.code!=404:raise
            req("POST",base,{"rowId":cfg,"permissions":['read("users")'],"data":{"config":cfg,"source":source,"sha256":sha}})
            row=req("GET",base+"/"+cfg)
        if row.get("source")!=source or row.get("config")!=cfg or row.get("sha256")!=sha or row.get("$permissions")!=['read("users")']:
            raise ValueError(f"{cfg} has unexpected contents or permissions; not modifying it.")
        print(cfg,len(data),sha)
class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self,*args,**kwargs): return None
if __name__=="__main__":
    try: run(sys.argv[1])
    except urllib.error.HTTPError as e:sys.exit(f"Appwrite returned HTTP {e.code}.")
