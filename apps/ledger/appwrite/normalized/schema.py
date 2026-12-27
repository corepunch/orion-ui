"""Fresh normalized Appwrite schema; generated solely from native ledger.orion.

No operator credentials, no network access, no old cloud database migration.
The native XML schema remains the authority for business field definitions.
"""
import argparse
import datetime
import hashlib
import json
import math
from pathlib import Path
import re
import xml.etree.ElementTree as ET

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parents[1] / "ledger.orion"
MIN_VERSION = 8
I32 = (-(1 << 31), (1 << 31) - 1)
I64 = (-(1 << 63), (1 << 63) - 1)

def col(key, kind, size=None, required=False):
    return {"key": key, "type": kind, "required": required, **({"size": size} if size is not None else {})}

def index(key, kind, fields, orders=None):
    return {"key": key, "type": kind, "attributes": fields, **({"orders": orders} if orders else {})}

def table_meta(name, columns, indexes):
    return {"id": name, "rowSecurity": True, "permissions": [], "columns": columns, "indexes": indexes}

def generate(source=SOURCE):
    db = ET.parse(source).find(".//database[@name='ib']")
    version = int(db.attrib["version"])
    tables = {}
    storage = []
    for t in db.findall("table"):
        if t.get("transient") == "true":
            continue
        name = t.attrib["name"]
        since = int(t.get("since-version", MIN_VERSION))
        fields = {}
        columns = [col("book_key","varchar",64,True), col("seed_key","varchar",64,True), col("ord","integer",required=True)]
        for f in t.findall("field"):
            if f.get("computed"):
                continue
            key, kind = f.attrib["name"], f.attrib["type"]
            field_since = int(f.get("since-version", max(since, 9) if f.get("local-only") == "true" else since))
            info = {"type":kind, "since":field_since}
            if kind in ("string","date"):
                length = int(f.get("length","11" if kind=="date" else "256"))
                info["length"] = length
                columns.append(col(key,"varchar",length) if length<=768 else col(key,"text"))
            else:
                columns.append(col(key,{"integer":"integer","int64":"bigint","double":"double","boolean":"boolean"}[kind], required=key=="id"))
            if f.get("relation"):
                info["relation"] = f.get("relation")
            fields[key] = info
        if fields.get("id",{}).get("type")!="integer":
            raise ValueError(f"{name}: invalid native identity")
        tables[name] = {"since":since,"fields":fields}
        indexes=[
            index("native_identity","unique",["book_key","seed_key","id"]),
            index("native_order","unique",["book_key","seed_key","ord"],["ASC","ASC","ASC"])]
        # Ordinary draft posting loads complete affected child groups only.
        # Include the deterministic native ID for bounded keyset pagination.
        if name in ("doc_lines","entries","posting_revisions","asset_lines","payroll_lines"):
            indexes.append(index("document_group","key",["book_key","seed_key","document_id","id"],["ASC"]*4))
        if name=="bank_allocations":
            for parent in ("document_id","invoice_id"):
                indexes.append(index(parent+"_group","key",["book_key","seed_key",parent,"id"],["ASC"]*4))
        # Fresh v11 server-owned reverse-reference indexes for safe draft
        # deletion. Every key begins with the private book/seed namespace;
        # existence checks use exact target ID(s), never scan unrelated rows.
        reverse={
            "documents":(("correction_of",),),
            "entries":(("source_line",),),
            "revision_lines":(("source_line_id",),),
            "stock_operations":(("document_id",),),
            "reversal_links":(("original_id",),("reversal_id",)),
            "issued_originals":(("document_id",),),
            "supplier_originals":(("document_id",),),
            "import_document_details":(("document_id",),),
            "revision_bank_allocations":(("invoice_id",),),
            "import_sources":(("table_name","record_id"),),
        }
        for keys in reverse.get(name,()):
            if all(k in fields for k in keys):
                indexes.append(index("_".join(keys)+"_ref","key",["book_key","seed_key",*keys]))
        storage.append(table_meta("n_"+name,columns,indexes))
    storage.append(table_meta("n_revisions",[
        col("book_key","varchar",64,True),col("seed_key","varchar",64,True),
        col("revision","integer",required=True),col("token_hash","varchar",64,True),
        col("request_hash","varchar",64,True),col("root","mediumtext",required=True),
        col("delta","mediumtext",required=True),col("actor_generation","varchar",64,True)],[
        index("book_revision","unique",["book_key","revision"]),
        index("book_receipt","unique",["book_key","token_hash"]),
        index("latest","key",["book_key","revision"],["ASC","DESC"])]))
    storage.append(table_meta("n_seed_intents",[
        col("book_key","varchar",64,True),col("seed_key","varchar",64,True),
        col("token_hash","varchar",64,True),col("request_hash","varchar",64,True),
        col("actor_generation","varchar",64,True)],[
        index("book_seed","unique",["book_key"])]))
    return {"version":version,"tables":tables,"storage":storage}

def load_schema(path=HERE/"schema.json"):
    return json.loads(Path(path).read_text(encoding="utf-8"))

def schema_for(version, schema=None):
    schema = load_schema() if schema is None else schema
    if type(version) is not int or not MIN_VERSION <= version <= schema["version"]:
        raise ValueError("Unsupported native schema version")
    return {t:{f:i for f,i in v["fields"].items() if i["since"]<=version}
            for t,v in schema["tables"].items() if v["since"]<=version}

def validate_root(root, schema=None):
    if type(root) is not dict or set(root)-{"orion-version","orion-history"}:
        raise ValueError("Unknown native root metadata")
    v=root.get("orion-version")
    if type(v) is not str or not re.fullmatch(r"[1-9][0-9]*",v):
        raise ValueError("Missing or invalid native version")
    version=int(v)
    schema_for(version,schema)
    if "orion-history" in root:
        h=root["orion-history"]
        if type(h) is not str or not re.fullmatch(r"[1-9][0-9]*(,[1-9][0-9]*)*",h):
            raise ValueError("Invalid native history")
        ns=[int(x) for x in h.split(",")]
        if ns[-1]!=version or any(b!=a+1 for a,b in zip(ns,ns[1:])):
            raise ValueError("Invalid native history")
    return version

def current_cloud_root(root, schema=None):
    """The fresh cloud accepts exactly the current native envelope, not migration history."""
    schema=load_schema() if schema is None else schema
    version=validate_root(root,schema)
    if root!={"orion-version":str(schema["version"])}:
        raise ValueError("Cloud requires the exact current native book envelope")
    return version

def xml_text(value):
    return all(c in "\t\n\r" or 0x20<=ord(c)<=0xD7FF or 0xE000<=ord(c)<=0xFFFD or 0x10000<=ord(c)<=0x10FFFF for c in value)

def native_double(value):
    """JSON number as emitted by the native binary64/Orion Lua codec.

    The native wire formatter uses 17 significant digits. Parsing that number
    gives the same JSON numeric representation on both sides, including
    integer-looking integral values and canonical positive zero. Exact
    integer/int64 schema fields never pass through this function.
    """
    if type(value) not in (int,float,str):
        raise ValueError("Invalid native double")
    try:
        n=float(value)
        exact_integer=(value if type(value) is int else
                       int(value) if type(value) is str and re.fullmatch(r"[+-]?[0-9]+",value) else None)
        if not math.isfinite(n) or (exact_integer is not None and n!=exact_integer):
            raise ValueError("Invalid or inexact native double")
    except (ValueError,OverflowError):
        raise ValueError("Invalid or inexact native double") from None
    if n==0:return 0
    return json.loads(format(n,".17g"))

def validate_row(table, row, version, schema=None):
    fields = schema_for(version,schema).get(table)
    if fields is None or type(row) is not dict or type(row.get("id")) is not int or not 1<=row["id"]<=I32[1]:
        raise ValueError("Unknown table or native identity")
    for field,v in row.items():
        info=fields.get(field)
        if info is None:
            raise ValueError(f"Unknown field: {table}.{field}")
        kind=info["type"]
        if kind in ("integer","int64"):
            lo,hi= I32 if kind=="integer" else I64
            valid=type(v) is int and lo<=v<=hi
        elif kind=="double":
            valid=type(v) in (float,int)
            if valid:
                try:native_double(v)
                except ValueError:valid=False
        elif kind=="boolean":
            valid=type(v) is bool
        elif kind in ("date","string"):
            # Native buffers include the terminating NUL. Dates deliberately
            # permit the native empty value, never convert a civil date to UTC.
            valid=type(v) is str and xml_text(v) and len(v.encode("utf-8"))<info["length"]
            if valid and kind=="date" and v:
                try:
                    valid=bool(re.fullmatch(r"[0-9]{4}-[0-9]{2}-[0-9]{2}",v)) and datetime.date.fromisoformat(v).isoformat()==v
                except ValueError:
                    valid=False
        else:
            valid=False
        if not valid:
            raise ValueError(f"Invalid native field {table}.{field}")

def parse_native(data, schema=None):
    """Read materialized fixture or native export; preserve fields and row order."""
    if b"<!DOCTYPE" in data.upper():
        raise ValueError("DTD not allowed")
    root=ET.fromstring(data)
    if root.tag!="ib":
        raise ValueError("Not a native Ledger book")
    version=validate_root(root.attrib,schema)
    fields=schema_for(version,schema)
    all_rows={}
    for t in root:
        if t.tag in all_rows or t.tag not in fields or t.attrib:
            raise ValueError("Duplicate or unknown table")
        rows,ids=[],set()
        for r in t:
            raw=dict(r.attrib)
            for f in r:
                if f.tag in raw or len(f) or f.attrib:
                    raise ValueError("Duplicate or structured field")
                raw[f.tag]=f.text or ""
            row={}
            for k,v in raw.items():
                typ=fields[t.tag].get(k,{}).get("type")
                if typ in ("integer","int64"):
                    if not re.fullmatch(r"[+-]?[0-9]+",v):
                        raise ValueError("Invalid integer")
                    row[k]=int(v)
                elif typ=="double":
                    row[k]=native_double(v)
                elif typ=="boolean":
                    if v not in ("0","1","false","true"):
                        raise ValueError("Invalid boolean")
                    row[k]=v in ("1","true")
                else:
                    row[k]=v
            validate_row(t.tag,row,version,schema)
            if row["id"] in ids:
                raise ValueError("Duplicate native row identity")
            ids.add(row["id"])
            rows.append(row)
        all_rows[t.tag]=rows
    return {"root":dict(root.attrib),"tables":all_rows}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--source",type=Path,default=SOURCE)
    p.add_argument("--output",type=Path,default=HERE/"schema.json")
    p.add_argument("--verify",action="store_true")
    args=p.parse_args()
    generated=json.dumps(generate(args.source),ensure_ascii=False,indent=2,sort_keys=True)+"\n"
    if args.verify:
        if args.output.read_text(encoding="utf-8")!=generated:
            raise SystemExit("Generated schema differs from native source")
    else:
        args.output.write_text(generated,encoding="utf-8")
    print(hashlib.sha256(generated.encode()).hexdigest())

if __name__=="__main__":
    main()
