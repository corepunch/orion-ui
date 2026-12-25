"""Authoring tools share the app's non-executing Lua data reader and generated schema.
The returned Element is an in-memory adapter to the original accounting validators.
No country XML is authored, serialized, generated or packaged.
"""
from functools import lru_cache
import json
from pathlib import Path
import shutil
import subprocess
import xml.etree.ElementTree as ET

ROOT=Path(__file__).resolve().parents[1]
@lru_cache(maxsize=1)
def schema():
    cfg=ET.parse(ROOT/'ledger.orion').find(".//database[@name='cfg']")
    return {t.get('name'):{f.get('name'):{'kind':f.get('type'),'length':int(f.get('length',0))} for f in t.findall('field')} for t in cfg.findall('table')}

def read_country(path):
    lua=next((x for name in ('lua5.4','lua5.5','lua') if (x:=shutil.which(name))),None)
    if not lua:raise ValueError('Ledger country authoring tools require Lua 5.4+ (the native app embeds Lua).')
    p=subprocess.run([lua,'-E',str(ROOT/'tools/read_country.lua'),str(path),str(ROOT/'config_data.lua'),
                      str(ROOT.parents[1]/'share/lua/orion/json.lua')], input=json.dumps(schema()),text=True,
                      capture_output=True,timeout=12)
    if p.returncode:raise ValueError(p.stderr.splitlines()[0][:500] if p.stderr else 'invalid country configuration')
    return json.loads(p.stdout)

def legacy_row_tag(table):
    # Existing Orion XML row names: plural table names, with one irregular case.
    return 'payroll_tax' if table=='payroll_taxes' else table[:-1]

def element(path):
    tables=read_country(path);root=ET.Element('cfg')
    for table,rows in tables.items():
        group=ET.SubElement(root,table); name=legacy_row_tag(table)
        for row in rows:
            ET.SubElement(group,name,{k:('1' if v else '0') if isinstance(v,bool) else str(v) for k,v in row.items()})
    return root
