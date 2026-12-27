"""Generate one fresh, explicit Appwrite CLI plan from native+registry schemas.

This tool never connects to Appwrite, creates data, or modifies old databases.
The operator must separately authorize creation in an empty project/database.
Do not use declarative 'push tables': removed fields can be deleted by push.
"""
import argparse
import json
from pathlib import Path
import re
import schema

HERE = Path(__file__).resolve().parent
ID = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,35}\Z")
FRESH_DB = re.compile(r"ledger-normalized-[A-Za-z0-9]{1,14}\Z")
OFFPAGE = {"text","mediumtext","longtext"}
SIZES={"integer":4,"bigint":8,"double":8,"boolean":1,**dict.fromkeys(OFFPAGE,20)}

def capacity(tables):
    widths=[]
    seen=set()
    for t in tables:
        name=t["id"]
        if not ID.fullmatch(name) or name in seen:
            raise ValueError("Invalid/duplicate table identity")
        seen.add(name)
        if t.get("permissions")!=[] or t.get("rowSecurity") is not True:
            raise ValueError("Unsafe table access")
        cs=t["columns"]
        columns={c["key"]:c for c in cs}
        if len(columns)!=len(cs) or any(not ID.fullmatch(k) for k in columns):
            raise ValueError("Invalid/duplicate column key")
        widths_by_key={}
        for c in cs:
            if c["type"]=="varchar":
                if type(c.get("size")) is not int or not 1<=c["size"]<=768:
                    raise ValueError("Invalid inline varchar")
                widths_by_key[c["key"]]=4*c["size"]+2
            elif c["type"] in SIZES and "size" not in c:
                widths_by_key[c["key"]]=SIZES[c["type"]]
            else:
                raise ValueError("Unsupported column")
            if type(c.get("required")) is not bool:
                raise ValueError("Missing required flag")
        for i in t["indexes"]:
            if any(k not in columns or columns[k]["type"] in OFFPAGE for k in i["attributes"]):
                raise ValueError("Invalid index column")
            # Deliberately conservative 768B total key width, including
            # UTF8MB4 max and varchar overhead, despite wider modern adapters.
            if sum(widths_by_key[k] for k in i["attributes"])>768:
                raise ValueError("Composite index is too wide")
        width=sum(widths_by_key.values())
        if width>60000 or len(cs)>1000 or len(t["indexes"])>60:
            raise ValueError("Schema exceeds conservative adapter envelope")
        widths.append({"table":name,"inline_estimate":width,"columns":len(cs),"indexes":len(t["indexes"])})
    return widths

def expected_tables(native, registry, *, r1=False):
    tables=native["storage"]+registry["tables"]
    if {t["id"] for t in registry["tables"]}!={"account_generations","books","demo_slots"}:
        raise ValueError("Unexpected registry schema")
    if r1:
        overlay=json.loads((HERE/"account_lifecycle_schema.json").read_text(encoding="utf-8"))
        additions=overlay["addColumns"]
        if not additions.keys() <= {t["id"] for t in tables}:
            raise ValueError("Unknown table in lifecycle schema")
        tables=[{**t, "id":"r1_"+t["id"], "columns":t["columns"]+additions.get(t["id"],[])}
                for t in tables+overlay["tables"]]
    return tables

def plan(project, database, native, registry, *, r1=False):
    if not ID.fullmatch(project) or not FRESH_DB.fullmatch(database):
        raise ValueError("Explicit fresh target required (ledger-normalized-<suffix>)")
    tables=expected_tables(native, registry, r1=r1)
    rows=capacity(tables)
    commands=[["appwrite","tablesdb","create","--database-id",database,"--name","Ledger normalized","--enabled=false"]]
    for t in tables:
        args=["appwrite","tablesdb","create-table","--database-id",database,"--table-id",t["id"],
              "--name",t["id"],"--enabled","--row-security"]
        for col in t["columns"]:
            args+=["--columns",json.dumps(col,separators=(",",":"))]
        for idx in t["indexes"]:
            args+=["--indexes",json.dumps(idx,separators=(",",":"))]
        commands.append(args)
    return {"mode":"offline plan; create only, no migration, no live execution",
            "projectId":project,"databaseId":database,
            "precondition":"Confirm project and fresh database slot; abort if database already exists. Require API readback enabled=false for database; API-key access only. CLI flag syntax must be verified for the installed version or use REST enabled:false. Verify exact returned schema, ACL, available status and row byte limits after creation; never repurpose legacy ledger.",
            "counts":{"tables":len(rows),"columns":sum(r["columns"] for r in rows),"indexes":sum(r["indexes"] for r in rows),"max_row":max(rows,key=lambda r:r["inline_estimate"])},
            "commands":commands}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--project",required=True)
    p.add_argument("--database",required=True)
    p.add_argument("--source",type=Path,default=schema.SOURCE)
    p.add_argument("--schema",type=Path,default=HERE/"schema.json")
    p.add_argument("--registry",type=Path,default=HERE.parent/"identity"/"schema.json")
    p.add_argument("--r1",action="store_true",help="Include the R1 table prefix and lifecycle schema")
    a=p.parse_args()
    native=schema.load_schema(a.schema)
    if native!=schema.generate(a.source):
        raise SystemExit("Native schema changed: regenerate and verify")
    registry=json.loads(a.registry.read_text(encoding="utf-8"))
    print(json.dumps(plan(a.project,a.database,native,registry,r1=a.r1),indent=2,ensure_ascii=False))

if __name__=="__main__":
    main()
