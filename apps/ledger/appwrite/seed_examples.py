#!/usr/bin/env python3
"""Publish only immutable cloud-enabled release fixtures. Never read a user book."""
import argparse, hashlib, json, re, sys
import xml.etree.ElementTree as ET
from pathlib import Path
import urllib.request, urllib.error
from provision import ROOT, ENDPOINT, PROJECT, DB, api_key
sys.path.insert(0, str(ROOT / "tools"))
from release_profiles import RELEASE_COUNTRIES

RETIRED = {"ru-2003":"afe13d1217106055067352115c6db6e614e40b524538e42b2c6a8c5d25222ef5",
           "de-2003":"89f7ff68aa015a54cd54a2ac46df2fb5d73345586ec14f9e407a6e1fe6293bb5"}

def current_examples():
    catalog=ET.parse(ROOT/"share/configurations/index.xml")
    rows=catalog.findall("./configurations/configuration")
    allowed={f"{country}-2026" for country in RELEASE_COUNTRIES}
    flagged=[c.get("code") for c in rows if c.get("cloud_example")=="1"]
    unexpected=[code for code in flagged if code not in allowed and code!="ru-2026"]
    values=[code for code in flagged if code in allowed]
    if (unexpected or not values or len(set(values))!=len(values) or
        any(not isinstance(c,str) or not re.fullmatch(r"[a-z]{2}-[0-9]{4}",c) or c in RETIRED for c in values)):
        raise ValueError("Invalid current cloud example catalog")
    return values

def run(env,retire=False):
    key=api_key(env);opener=urllib.request.build_opener(urllib.request.ProxyHandler({}),NoRedirect())
    def req(method,path,body=None):
        data=json.dumps(body).encode() if body else None
        request=urllib.request.Request(ENDPOINT+path,data,headers={"X-Appwrite-Project":PROJECT,"X-Appwrite-Key":key,"Content-Type":"application/json"},method=method)
        with opener.open(request,timeout=30) as reply:
            raw=reply.read();return json.loads(raw) if raw else None
    base=f"/tablesdb/{DB}/tables/example_templates/rows"
    for cfg in current_examples():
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
    # This operation is optional and may address only the two literal template IDs.
    # Never enumerate, inspect, reassign or delete any private user's rows.
    if retire:
        for code,expected in RETIRED.items():
            path=base+"/"+code
            try:row=req("GET",path)
            except urllib.error.HTTPError as e:
                if e.code==404:continue
                raise
            if (row.get("config")!=code or row.get("sha256")!=expected or
                hashlib.sha256(row.get("source","").encode("utf-8")).hexdigest()!=expected or
                row.get("$permissions")!=['read("users")']):
                raise ValueError("Unexpected archived template, refusing removal: "+code)
            req("DELETE",path)
            try:req("GET",path)
            except urllib.error.HTTPError as e:
                if e.code==404:print(code,"retired exact immutable shared template");continue
                raise
            raise ValueError("Retired template still present: "+code)
class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self,*args,**kwargs): return None
if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("env_file")
    parser.add_argument("--retire-verified-2003-templates",action="store_true",help="only after current demos and this release are verified")
    args=parser.parse_args()
    try: run(args.env_file,args.retire_verified_2003_templates)
    except urllib.error.HTTPError as e:sys.exit(f"Appwrite returned HTTP {e.code}.")
