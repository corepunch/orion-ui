#!/usr/bin/env python3
"""Verify exported isolated Appwrite table metadata locally; never query cloud."""
import argparse
import hashlib
import json
from pathlib import Path
import re

SPEC=Path(__file__).with_name("qualification-schema.json")


def verify(database, actual):
    spec=json.loads(SPEC.read_text())
    if not re.fullmatch(spec["databaseIdPattern"],database):
        raise ValueError("Qualification database name required")
    if set(actual)!= {table["id"] for table in spec["tables"]}:
        raise ValueError("Unexpected qualification table set")
    for wanted in spec["tables"]:
        table=actual[wanted["id"]]
        if table.get("$id")!=wanted["id"] or table.get("databaseId")!=database or table.get("rowSecurity") is not True or table.get("$permissions")!=[] or table.get("enabled") is not True:
            raise ValueError("Incorrect private table identity/access configuration")
        cols={c["key"]:c for c in table["columns"]}
        if len(cols)!=len(table["columns"]) or set(cols)!={c["key"] for c in wanted["columns"]}:
            raise ValueError("Column set mismatch")
        for c in wanted["columns"]:
            found=cols[c["key"]]
            if any(found.get(k)!=v for k,v in c.items()) or found.get("status")!="available":
                raise ValueError("Column definition unavailable or incorrect")
        indexes={i["key"]:i for i in table["indexes"]}
        if len(indexes)!=len(table["indexes"]) or set(indexes)!={i["key"] for i in wanted["indexes"]}:
            raise ValueError("Index set mismatch")
        for i in wanted["indexes"]:
            found=indexes[i["key"]]
            if any(found.get(k)!=v for k,v in i.items()) or found.get("status")!="available":
                raise ValueError("Index definition unavailable or incorrect")
    return hashlib.sha256(SPEC.read_bytes()).hexdigest()


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("database")
    p.add_argument("metadata",type=Path,help="Authorized isolated table metadata export, keyed by table ID")
    a=p.parse_args()
    print(verify(a.database,json.loads(a.metadata.read_text())))
