"""Existing private records, not an active demo. No credentials or real book needed."""
import argparse, hashlib, json, subprocess, tempfile
from pathlib import Path
import xml.etree.ElementTree as ET

# Exact old chart IDs carry object identity. Deliberately include a private custom account.
SAMPLE=b'''<ib orion-version="8">
<organizations><organization id="1" name="Synthetic retired book"/></organizations>
<ext_subconto_kinds><ext_subconto_kind id="10000001" code="SYN" name="Synthetic analytic" table="analytic_items"/></ext_subconto_kinds>
<ext_accounts><ext_account id="10000001" subconto_kind_id="10000001" code="SYN.88" name="Synthetic owned account" kind="A"/></ext_accounts>
</ib>'''
def verify_chart(path,code):
    chart=ET.parse(path).getroot()
    accounts=chart.findall('./accounts/account')
    assert len(accounts)==({'ru-2003':68,'de-2003':30}[code]+1)
    ext=[a for a in accounts if a.get('code')=='SYN.88']
    assert len(ext)==1 and ext[0].get('id')=='10000001' and ext[0].get('name')=='Synthetic owned account'
    assert chart.find('./subconto_kinds/subconto_kind[@code="SYN"]') is not None
    fp=json.loads((Path(__file__).parent/'fixtures/country_data_parity.json').read_text())['retired_charts'][code]
    base={t:[r.attrib for r in chart.find(t) if int(r.get('id'))!=10000001] for t in ('accounts','subconto_kinds')}
    assert hashlib.sha256(json.dumps(base,sort_keys=True,ensure_ascii=False,separators=(',',':')).encode()).hexdigest()==fp
    assert not len(chart.find('doc_types')) and not len(chart.find('vat_rates'))
def main(checker, startup=None):
    with tempfile.TemporaryDirectory() as temp:
        base=Path(temp);book=base/'private.xml';book.write_bytes(SAMPLE)
        for code in ('ru-2003','de-2003'):
            dest=base/code
            run=lambda:subprocess.run([str(checker),'--archive-local',code,str(book),str(dest)],capture_output=True)
            result=run();assert result.returncode==0,result.stderr.decode()
            assert book.read_bytes()==SAMPLE==(dest/'infobase.xml').read_bytes()
            verify_chart(dest/'account-chart.xml',code)
            assert run().returncode!=0 and (dest/'infobase.xml').read_bytes()==SAMPLE
            if startup:
                normal=base/('normal-'+code)
                rc=subprocess.run([str(startup),'--recover-local',code,str(book),str(normal)],capture_output=True)
                assert rc.returncode==0,rc.stderr.decode()
                assert (normal/'infobase.xml').read_bytes()==SAMPLE
                verify_chart(normal/'account-chart.xml',code)
        absent=base/'absent'
        assert subprocess.run([str(checker),'--archive-local','de-2026',str(book),str(absent)],capture_output=True).returncode
        assert not absent.exists()
    print('Both original charts restored with private imported account/analytics, exact book bytes; overwrite and current profile refused.')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--checker',type=Path,required=True)
    p.add_argument('--startup',type=Path)
    a=p.parse_args();main(a.checker.resolve(),a.startup.resolve() if a.startup else None)
