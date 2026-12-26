#!/usr/bin/env python3
"""Current native report output across four profiles, through actual Functions/typed mock TablesDB.
No network, secrets, or real books. Fresh tiny reviewed fixtures are produced by actual posting.
"""
import argparse
from copy import deepcopy
import json
import os
from pathlib import Path
import subprocess
import tempfile
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from appwrite_romashka_normalized_tables import Fixture

ROOT=Path(__file__).resolve().parents[3]
PROTOCOL=ROOT/'apps/ledger/appwrite/normalized'
PROFILES={'gb-2026':(4801,12004,16805),'ie-2026':(4921,12304,17225),
          'nz-2026':(4601,11503,16104),'mt-2026':(4721,11804,16525)}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary',type=Path,required=True)
    arg=parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='ledger-report-native-') as tmp:
        subprocess.run([str(arg.binary.resolve())],cwd=ROOT,
                       env={**os.environ,'LEDGER_REPORT_CAPTURE_DIR':tmp},check=True,timeout=60)
        for profile,(opening,turnover,closing) in PROFILES.items():
            fake=Fixture(PROTOCOL)
            import schema
            source=schema.parse_native((Path(tmp)/(profile+'.xml')).read_bytes())
            assert source['root']=={'orion-version':'11'}
            tables=source['tables'];docs={r['id']:r for r in tables['documents']}
            actual=[r for r in tables['entries'] if docs[r['document_id']]['posted']]
            assert all(r['exact_money'] for r in actual)
            assert sum(r['amount_minor'] for r in actual if r['date']<'2027-02-01')==opening
            assert sum(r['amount_minor'] for r in actual if '2027-02-01'<=r['date']<='2027-02-28')==turnover
            assert opening+turnover==closing
            assert len(tables['reversal_links'])==1 and len(tables['period_closures'])==1
            assert not tables['report_settings'], "no persisted report period in the current cloud book"
            fake.approve_reviewed_seed(source,fake.store_module.canonical(source))
            result=fake.handle('seed',{'name':'Romashka native fixture','t':'qa-management-'+profile,'snapshot':source})
            assert result['r']==1
            prior=fake.counts()
            before=deepcopy(fake.endpoint.rows)
            with subprocess.Popen([str(arg.binary.resolve()),'--normalized-reopen',str(PROTOCOL/'client.lua'),profile],
                                  cwd=ROOT,stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True,bufsize=1) as proc:
                assert proc.stdin and proc.stdout
                for line in proc.stdout:
                    if 'ROMASHKA_RPC ' not in line:
                        print(line,end='',flush=True)
                        continue
                    prefix,request=line.split('ROMASHKA_RPC ',1)
                    if prefix:print(prefix,end='',flush=True)
                    req=json.loads(request)
                    assert req['operation'] in ('open','page'), 'Report must not request a save'
                    res=fake.handle(req['operation'],req['request'],raw=req['envelope'])
                    proc.stdin.write(json.dumps({'ok':True,'value':res},separators=(',',':'))+'\n')
                    proc.stdin.flush()
                assert proc.wait(timeout=30)==0
            assert fake.counts()==prior and fake.endpoint.rows==before
            print(profile,'actual typed committed reopen and native report HTML exact; no persistence requests',flush=True)
if __name__=='__main__':main()
