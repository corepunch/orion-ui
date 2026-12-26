#!/usr/bin/env python3
"""Build a dry qualification Function directory, never deploy or provision."""
import argparse
import hashlib
from pathlib import Path
import shutil
import json

source=Path(__file__).resolve().parent
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("destination",type=Path)
args=parser.parse_args()
args.destination.mkdir(parents=False,exist_ok=False)
files={p:source/p for p in ("main.py","appwrite_backend.py","prototype.py","qualification-schema.json")}
files["ledger_appwrite_schema.json"]=source.parents[1]/"share/ledger_appwrite_schema.json"
receipt={}
for name,path in files.items():
    raw=path.read_bytes()
    target=args.destination/name
    with target.open("xb") as f:f.write(raw)
    receipt[name]=hashlib.sha256(raw).hexdigest()
print(json.dumps(receipt,sort_keys=True,indent=2))
