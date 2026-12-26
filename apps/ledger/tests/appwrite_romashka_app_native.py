#!/usr/bin/env python3
"""Actual public native Ledger account and storage seam, fake execution HTTP only."""
import argparse
import importlib.util
import json
from pathlib import Path
import shutil
import tempfile
import sys
import xml.etree.ElementTree as ET

ROOT=Path(__file__).resolve().parents[3]

def load(name):
    spec=importlib.util.spec_from_file_location(name,Path(__file__).with_name(name+'.py'))
    assert spec.loader
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    return module


def verify_public_stage():
    built=ROOT/'build/share/ledger'
    assert built.is_dir(),'Run make share before testing staged public resources'
    config=json.loads((built/'appwrite-v5.json').read_text())
    assert config['enabled'] is False and config['reviewed_example'] is None
    assert {p.name for p in built.glob('*appwrite*')}=={'appwrite_v5.lua','appwrite-v5.json','appwrite-v5-client.lua','appwrite-v5-schema.json'}
    sys.path.insert(0,str(ROOT/'apps/ledger/tools'))
    import release_profiles
    countries={'de-2026','gb-2026','ie-2026','nz-2026','mt-2026'}
    for layout,relative in (('bundle','root/orion/share/ledger/configurations'),('package','opt/orion/share/ledger/configurations')):
        with tempfile.TemporaryDirectory(prefix='orion-'+layout+'.') as tmp:
            stage=Path(tmp);destination=stage/relative;destination.parent.mkdir(parents=True)
            shutil.copytree(built/'configurations',destination)
            release_profiles.filter_stage(stage,layout,ROOT/'apps/ledger/share/configurations')
            rows=ET.parse(destination/'index.xml').getroot().find('configurations').findall('configuration')
            assert {r.get('code') for r in rows}==countries
            assert {p.name for p in destination.iterdir() if p.is_dir()}==countries
    print('Actual built public bundle/package stage has exactly DE, GB, IE, NZ, MT; reviewed RU example absent, legacy provider resources absent, production config disabled.',flush=True)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary',type=Path,default=ROOT/'build/bin/test_ledger_appwrite_romashka_test')
    p.add_argument('--protocol',type=Path,default=ROOT/'apps/ledger/appwrite/normalized')
    p.add_argument('--wrapper',type=Path,default=ROOT/'apps/ledger/share/appwrite_v5.lua')
    a=p.parse_args()
    runner=load('appwrite_romashka_normalized_native')
    fixture_module=load('appwrite_romashka_normalized_tables')
    with tempfile.TemporaryDirectory(prefix='ledger-v5-native-app-') as tmp:
        work=Path(tmp);protocol=work/'normalized'
        shutil.copytree(a.protocol,protocol,ignore=shutil.ignore_patterns('__pycache__','reviewed-example.json'))
        shutil.copytree(a.protocol.parent/'identity',work/'identity',ignore=shutil.ignore_patterns('__pycache__'))
        codec=work/'orion/lua/orion';codec.mkdir(parents=True)
        (codec/'json.lua').symlink_to(ROOT/'share/lua/orion/json.lua')
        share=work/'ledger';disabled=work/'ledger-disabled'
        for path,enabled in ((share,True),(disabled,False)):
            path.mkdir()
            shutil.copyfile(a.wrapper,path/'appwrite_v5.lua')
            shutil.copyfile(protocol/'client.lua',path/'appwrite-v5-client.lua')
            shutil.copyfile(protocol/'schema.json',path/'appwrite-v5-schema.json')
            (path/'appwrite-v5.json').write_text(json.dumps({'enabled':enabled,'function_id':'ledger-v5','reviewed_example':'ru-2026' if enabled else None}))
        fixture=fixture_module.Fixture(protocol,verify_draft=True,wrapper_mode=True)
        runner.run(a.binary,protocol/'client.lua',fixture,draft=True,wrapper_share=share,disabled_share=disabled)
        fixture.verify_transaction_limit();fixture.verify_private_old_protocol_refusal()
        print('Actual native C public session/login/example/save/logout + shipping wrapper verified with no live HTTP.',flush=True)
    verify_public_stage()

if __name__=='__main__':main()
