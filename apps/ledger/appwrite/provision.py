#!/usr/bin/env python3
"""Generate and non-destructively provision Ledger's Appwrite TablesDB schema."""
import argparse, concurrent.futures, json, os, re, shlex, shutil, subprocess, sys, tempfile, time
from pathlib import Path
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
ENDPOINT = "https://fra.cloud.appwrite.io/v1"
PROJECT = "6b2eb951002b271cdaaa"
DB = "ledger"
META = "book_revisions"
PERMS = ['create("users")']

def native_types(generation=2):
    db = ET.parse(ROOT / "ledger.orion").find(".//database[@name='ib']")
    return {t.attrib["name"]: {f.attrib["name"]: f.attrib for f in t.findall("field") if not f.get("computed") and f.get("local-only") != "true"}
            for t in db.findall("table") if t.get("transient") != "true" and t.get("local-only") != "true" and (generation == 3 or not t.get("since-version"))}

def synthetic_fixture_v8(data):
    """Project a generated QA reference containing no local bank evidence."""
    root = ET.fromstring(data)
    if root.get("orion-version") == "8":
        return data
    if root.tag != "ib" or root.get("orion-version") != "9":
        raise ValueError("Unexpected synthetic Ledger fixture version")
    db = ET.parse(ROOT / "ledger.orion").find(".//database[@name='ib']")
    for table in db.findall("table"):
        rows = root.find(table.get("name"))
        if rows is None:
            continue
        if table.get("local-only") == "true":
            if len(rows) or rows.attrib:
                raise ValueError("Synthetic reference contains local-only rows")
            root.remove(rows)
            continue
        local_fields = [f for f in table.findall("field") if f.get("local-only") == "true"]
        for row in rows:
            for field in local_fields:
                name = field.get("name")
                empty = ("", "0") if field.get("type") == "integer" else ("",)
                if row.find(name) is not None or row.attrib.pop(name, "") not in empty:
                    raise ValueError("Synthetic reference contains local-only fields")
    history = root.attrib.pop("orion-history", None)
    if history:
        history = history.split(",")
        if len(history) < 2 or history[-1] != "9":
            raise ValueError("Unexpected synthetic Ledger migration history")
        root.set("orion-history", ",".join(history[:-1]))
    root.set("orion-version", "8")
    return ET.tostring(root, encoding="utf-8", xml_declaration=True)

def col(key, kind, size=None, required=False):
    return dict(key=key,type=kind,required=required,**({"size":size} if size else {}))

def tables(generation=2):
    data = {}
    for tbl, fs in native_types(generation).items():
        cols = [col("snapshot_id","varchar",36,True),col("row_order","integer",required=True)]
        for k,f in fs.items():
            kind=f["type"]
            if kind in ("integer","int64","double","boolean"):
                cols.append(col(k,{"integer":"integer","int64":"bigint","double":"double","boolean":"boolean"}[kind]))
            elif kind in ("string","date"):
                n=int(f.get("length","11" if kind=="date" else "256"))
                cols.append(col(k,"varchar",n) if n<=768 else col(k,"text"))
            else: raise ValueError(f"{tbl}.{k}: unsupported {kind}")
        data[tbl]=(cols,[dict(key="snapshot_rows",type="key",attributes=["snapshot_id","row_order"],orders=["ASC","ASC"])])
    data[META]=([col("book_key","varchar",36,True),col("revision","integer",required=True),col("manifest","mediumtext",required=True)],
                [dict(key="book_revision",type="key",attributes=["book_key","revision"],orders=["ASC","DESC"])])
    data["example_templates"]=([col("config","varchar",36,True),col("sha256","varchar",64,True),col("source","mediumtext",required=True)],[])
    return data

def api_key(path):
    if not path: return os.environ.get("APPWRITE_API_KEY","")
    found=[]
    for line in Path(path).read_text(encoding="utf-8-sig").splitlines():
        m=re.match(r"^\s*(?:export\s+)?APPWRITE_API_KEY\s*=\s*(.*)$",line)
        if m: found+=shlex.split(m[1],comments=True)
    if len(found)!=1 or not found[0]: raise ValueError("Expected one APPWRITE_API_KEY in the local environment file.")
    return found[0]

def private_cli(binary, home, key):
    # The CLI stores the actual key only in a private ephemeral HOME. Avoid exposing it in argv,
    # debug output, project config, or the user's global Appwrite login.
    private=home/"appwrite";private.mkdir(mode=0o700)
    pref=private/"prefs.json"; pref.write_text(json.dumps({"ledger":{"endpoint":ENDPOINT,"key":key},"current":"ledger"}));pref.chmod(0o600)
    cfg=home/"appwrite.config.json";cfg.write_text(json.dumps({"projectId":PROJECT,"endpoint":ENDPOINT}))
    env={"PATH":os.environ["PATH"],"HOME":str(home),"XDG_CONFIG_HOME":str(home),"NO_COLOR":"1"}
    def cli(*args):
        p=subprocess.run([binary,*args,"--config-file",str(cfg),"--raw"],env=env,cwd=home,capture_output=True,text=True,timeout=120)
        if p.returncode:
            err=(p.stderr+p.stdout).replace(key,"[redacted]").strip()
            raise RuntimeError(err[:500])
        return json.loads(p.stdout) if p.stdout.strip() else {}
    return cli

def cli_run(binary, home, key, *, verify_only=False,generation=2):
    cli=private_cli(binary,home,key)
    def get_or_create(get, create):
        try:return cli(*get)
        except RuntimeError as err:
            if verify_only or not any(x in str(err).lower() for x in ("not found","could not be found","not be found","not exist","not_found")): raise
        return cli(*create)
    database=get_or_create(["tablesdb","get","--database-id",DB],
                           ["tablesdb","create","--database-id",DB,"--name","Ledger","--enabled"])
    if database.get("$id")!=DB or not database.get("enabled"): raise RuntimeError("Unexpected or disabled database")
    def ensure(item):
        table,(cols,indexes)=item
        common=["--database-id",DB,"--table-id",table]
        permissions=[] if table=="example_templates" else PERMS
        args=["tablesdb","create-table",*common,"--name",table,"--enabled","--row-security"]
        if permissions: args+=["--permissions",*permissions]
        for x in cols: args+=["--columns",json.dumps(x,separators=(",",":"))]
        for x in indexes:args+=["--indexes",json.dumps(x,separators=(",",":"))]
        get=["tablesdb","get-table",*common]
        t=get_or_create(get,args)
        for wait in range(60):
            if (t.get("$id")!=table or not t.get("rowSecurity") or not t.get("enabled")
                    or sorted(t.get("$permissions",[]))!=permissions): raise RuntimeError(f"{table}: access policy differs; refusing to alter it.")
            actual={c["key"]:c for c in t.get("columns",[])}
            inds={i["key"]:i for i in t.get("indexes",[])}
            if set(actual)!=set(c["key"] for c in cols) or set(inds)!=set(i["key"] for i in indexes):
                raise RuntimeError(f"{table}: different schema; refusing to overwrite it")
            for c in cols:
                a=actual[c["key"]]
                if a['type']!=c['type'] or bool(a.get('required'))!=c['required'] or ('size' in c and a.get('size')!=c['size']):
                    raise RuntimeError(f"{table}.{c['key']}: column mismatch")
            for i in indexes:
                a=inds[i["key"]]
                if a["type"]!=i["type"] or (a.get("columns") or a.get("attributes"))!=i["attributes"] or a.get("orders")!=i["orders"]:
                    raise RuntimeError(f"{table}.{i['key']}: index mismatch")
            statuses=[a.get("status","available") for a in list(actual.values())+list(inds.values())]
            if all(s=="available" for s in statuses):return table
            if any(s not in ("available","processing","pending") for s in statuses):raise RuntimeError(f"{table}: unavailable schema")
            time.sleep(2);t=cli(*get)
        raise RuntimeError(f"{table}: schema did not finish")
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        for table in pool.map(ensure,tables(generation).items()): print(f"Verified {DB}/{table}",flush=True)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("--env-file");p.add_argument("--cli",default="appwrite");p.add_argument("--verify-only",action="store_true");p.add_argument("--show-schema",action="store_true");p.add_argument("--write-runtime-schema",action="store_true");p.add_argument("--generation",type=int,choices=(2,3),default=2,help="3 explicitly provisions the issued-original tables");args=p.parse_args()
    if args.write_runtime_schema:
        schema={t:{key:f["type"] for key,f in fs.items()} for t,fs in native_types(args.generation).items()}
        (ROOT/"share"/("ledger_appwrite_schema.json" if args.generation == 2 else "ledger_appwrite_schema_v3.json")).write_text(json.dumps(schema,indent=2,sort_keys=True)+"\n");sys.exit(0)
    if args.show_schema:
        print(json.dumps(tables(args.generation),indent=2));sys.exit(0)
    key=api_key(args.env_file); binary=shutil.which(args.cli)
    if not binary or not key: p.error("Install the official Appwrite CLI and provide the local provisioning key.")
    try:
        with tempfile.TemporaryDirectory(prefix="ledger-appwrite-") as home: cli_run(binary,Path(home),key,verify_only=args.verify_only,generation=args.generation)
    except Exception as e: print(f"Provisioning failed: {e}",file=sys.stderr);sys.exit(1)
