#!/usr/bin/env python3
"""Dry build only: new directory, verified generated schema, no deployment."""
import argparse
import hashlib
import json
from pathlib import Path
import schema

source=Path(__file__).resolve().parent
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("destination",type=Path)
parser.add_argument("--source",type=Path,default=schema.SOURCE)
args=parser.parse_args()
if schema.generate(args.source)!=schema.load_schema():
    raise ValueError("Generated normalized schema differs from canonical native source")
args.destination.mkdir(parents=False,exist_ok=False)
files={p:source/p for p in ("main.py","store.py","rest.py","schema.py","schema.json")}
files["registry.py"]=source.parent/"identity/registry.py"
files["registry-schema.json"]=source.parent/"identity/schema.json"
receipt={}
for name,path in files.items():
    raw=path.read_bytes()
    with (args.destination/name).open("xb") as f:f.write(raw)
    receipt[name]=hashlib.sha256(raw).hexdigest()
print(json.dumps(receipt,sort_keys=True,indent=2))
