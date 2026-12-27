#!/usr/bin/env python3
"""Dry build only: new directory, verified generated schema, no deployment."""
import argparse
import hashlib
import json
from pathlib import Path
import schema
from store import canonical,digest
from registry import REVIEWED_DEMO_PROFILES
from storage_policy import require_organization

source=Path(__file__).resolve().parent
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("destination",type=Path)
parser.add_argument("--source",type=Path,default=schema.SOURCE)
parser.add_argument("--reviewed-example",type=Path,help="independently materialized synthetic native fixture (optional)")
parser.add_argument("--reviewed-profile",choices=sorted(REVIEWED_DEMO_PROFILES))
parser.add_argument("--reviewed-digest",help="independently approved normalized sample digest")
parser.add_argument("--r1-role",choices=("accounts","demo"),help="Bind the deployment to the isolated R1 table set and exact Function")
args=parser.parse_args()
example=None
if args.reviewed_example or args.reviewed_digest or args.reviewed_profile:
    if not args.reviewed_example or not args.reviewed_digest or not args.reviewed_profile:raise ValueError("Reviewed fixture, profile and independently supplied digest required")
    example=schema.parse_native(args.reviewed_example.read_bytes())
    version=schema.current_cloud_root(example["root"])
    if set(example["tables"])!=set(schema.schema_for(version)):raise ValueError("Reviewed example must be a complete current native book")
    if digest(example)!=args.reviewed_digest:raise ValueError("Reviewed source digest mismatch")
    organizations=example["tables"]["organizations"]
    if len(organizations)!=1:raise ValueError("Exactly one reviewed demo organization required")
    require_organization(args.reviewed_profile,organizations[0])
    if not organizations[0].get("name"):raise ValueError("Reviewed demo name required")
if args.r1_role=="accounts" and example is not None:
    parser.error("The accounts deployment cannot package a sample")
if args.r1_role=="demo" and (args.reviewed_profile!="de-2026" or example is None or organizations[0]["name"]!="Musterfirma GmbH (DEMO)"):
    parser.error("The R1 demo deployment requires the reviewed German sample")
if schema.generate(args.source)!=schema.load_schema():
    raise ValueError("Generated normalized schema differs from canonical native source")
args.destination.mkdir(parents=False,exist_ok=False)
files={p:source/p for p in ("main.py","store.py","rest.py","schema.py","schema.json","public_demo.py","storage_policy.py","account_auth.py","account_portability.py")}
files["registry.py"]=source.parent/"identity/registry.py"
files["registry-schema.json"]=source.parent/"identity/schema.json"
files["account_lifecycle.py"]=source/"account_lifecycle.py"
files["account_lifecycle_schema.json"]=source/"account_lifecycle_schema.json"
receipt={}
for name,path in files.items():
    raw=path.read_bytes()
    with (args.destination/name).open("xb") as f:f.write(raw)
    receipt[name]=hashlib.sha256(raw).hexdigest()
if args.r1_role:
    raw=canonical({"role":args.r1_role,"sample":args.reviewed_digest})
    (args.destination/"r1.json").write_bytes(raw)
    receipt["r1.json"]=hashlib.sha256(raw).hexdigest()
if example is not None:
    raw=canonical(example)
    with (args.destination/"reviewed-example.json").open("xb") as f:f.write(raw)
    receipt["reviewed-example.json"]=hashlib.sha256(raw).hexdigest()
print(json.dumps({"files":receipt,"reviewed_example":None if example is None else {
    "profile":args.reviewed_profile,"name":example["tables"]["organizations"][0]["name"],"digest":args.reviewed_digest
}},sort_keys=True,indent=2,ensure_ascii=False))
