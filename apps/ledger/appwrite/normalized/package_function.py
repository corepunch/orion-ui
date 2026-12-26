#!/usr/bin/env python3
"""Dry build only: new directory, verified generated schema, no deployment."""
import argparse
import hashlib
import json
from pathlib import Path
import schema
from store import canonical,digest

source=Path(__file__).resolve().parent
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("destination",type=Path)
parser.add_argument("--source",type=Path,default=schema.SOURCE)
parser.add_argument("--reviewed-romashka",type=Path,help="independently materialized synthetic native fixture (optional)")
parser.add_argument("--reviewed-digest",help="independently approved normalized sample digest")
args=parser.parse_args()
example=None
if args.reviewed_romashka or args.reviewed_digest:
    if not args.reviewed_romashka or not args.reviewed_digest:raise ValueError("Both reviewed fixture and independently supplied digest required")
    example=schema.parse_native(args.reviewed_romashka.read_bytes())
    version=schema.current_cloud_root(example["root"])
    if set(example["tables"])!=set(schema.schema_for(version)):raise ValueError("Reviewed example must be a complete current native book")
    if digest(example)!=args.reviewed_digest:raise ValueError("Reviewed source digest mismatch")
if schema.generate(args.source)!=schema.load_schema():
    raise ValueError("Generated normalized schema differs from canonical native source")
args.destination.mkdir(parents=False,exist_ok=False)
files={p:source/p for p in ("main.py","store.py","rest.py","schema.py","schema.json","public_demo.py","storage_policy.py")}
files["registry.py"]=source.parent/"identity/registry.py"
files["registry-schema.json"]=source.parent/"identity/schema.json"
receipt={}
for name,path in files.items():
    raw=path.read_bytes()
    with (args.destination/name).open("xb") as f:f.write(raw)
    receipt[name]=hashlib.sha256(raw).hexdigest()
if example is not None:
    raw=canonical(example)
    with (args.destination/"reviewed-example.json").open("xb") as f:f.write(raw)
    receipt["reviewed-example.json"]=hashlib.sha256(raw).hexdigest()
print(json.dumps(receipt,sort_keys=True,indent=2))
