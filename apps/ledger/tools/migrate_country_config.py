#!/usr/bin/env python3
"""One-time, opt-in conversion of old country metadata (never a live book). Refuses overwrite."""
import argparse, json, math, sys
from pathlib import Path
import xml.etree.ElementTree as ET
sys.path.insert(0,str(Path(__file__).resolve().parent))
import country_data

def convert(path):
    if path.stat().st_size>2*1024*1024:raise ValueError("configuration exceeds size limit")
    data=path.read_bytes()
    if b'<!DOCTYPE' in data.upper() or b'<!ENTITY' in data.upper():raise ValueError("declarations not permitted")
    root=ET.fromstring(data)
    if root.tag!='cfg':raise ValueError("not a country configuration; business and exchange files are not accepted")
    def text_present(value):
        return bool(value and value.strip())
    if root.attrib or text_present(root.text):
        raise ValueError("unsupported root metadata; original left untouched")
    schema=country_data.schema();out=['-- Accounting data only. Posting behaviour is separate in rules.lua.','return {']
    for group in root:
        if group.tag not in schema:raise ValueError('unknown configuration table '+group.tag)
        if group.attrib or text_present(group.text) or text_present(group.tail):
            raise ValueError('unsupported group metadata in '+group.tag)
        out.append('  '+group.tag+' = {')
        for row in group:
            if row.tag!=country_data.legacy_row_tag(group.tag) or len(row) or text_present(row.text) or text_present(row.tail):
                raise ValueError('unsupported record shape in '+group.tag+'; cannot convert losslessly')
            fields=[]
            for key,raw in row.attrib.items():
                if key not in schema[group.tag]:raise ValueError(f'unknown field {group.tag}.{key}')
                kind=schema[group.tag][key]['kind']
                if kind=='boolean':
                    if raw not in ('0','1','true','false'):raise ValueError(f'invalid boolean {group.tag}.{key}')
                    val='true' if raw in ('1','true') else 'false'
                elif kind in ('integer','int64'):val=str(int(raw,10))
                elif kind in ('float','double'):
                    if not math.isfinite(float(raw)):raise ValueError('nonfinite number')
                    val=raw
                else:val=json.dumps(raw,ensure_ascii=False)
                fields.append(key+' = '+val)
            if group.tag=='import_options' and 'camt053_v08_preview' not in row.attrib:
                fields.append('camt053_v08_preview = false')  # no inferred preview entitlement
            out.append('    { '+', '.join(fields)+' },')
        out.append('  },')
    # Profiles from before the import-policy feature have no permissions. Never infer them.
    if root.find('import_options') is None:
        out.extend(['  import_options = {',
                    '    { id = 1, enterprise_data_xml = false, onecd_file = false, onecd_stage_xml = false, unf_odata_catalogs = false, camt053_v08_preview = false },',
                    '  },'])
    return '\n'.join([*out,'}'])+'\n'

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('old',type=Path);parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    # Validate a temp copy before publishing. "x" guarantees the selected destination is never replaced.
    from tempfile import TemporaryDirectory
    source=convert(args.old)
    with TemporaryDirectory() as d:
        test=Path(d)/'configuration.lua';test.write_text(source,encoding='utf-8');country_data.read_country(test)
    with args.output.open('x',encoding='utf-8') as f:f.write(source)
if __name__=='__main__':main()
