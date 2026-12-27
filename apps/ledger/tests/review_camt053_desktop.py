"""Actual offscreen native DE/GB/IE/MT file-picker cancel/select/preview, disposable QA book.
The committed online-provider test separately proves no storage request or dirty book.
"""
import argparse
import os
from pathlib import Path
from xml.etree import ElementTree
import subprocess
import tempfile
import time
from review_1c_desktop import ids, port, rc, take_shot

ROOT=Path(__file__).resolve().parents[3]

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--app',type=Path,required=True)
    parser.add_argument('--header',type=Path,required=True)
    parser.add_argument('--test-binary',type=Path,required=True)
    source=parser.add_mutually_exclusive_group()
    source.add_argument('--synthetic-book',type=Path,help='Read a disposable v11 QA snapshot with the fixture IBAN')
    source.add_argument('--posted',action='store_true',
                        help='Use test_ledger_management_report_test to compare retained native postings')
    parser.add_argument('--proof',type=Path,required=True)
    parser.add_argument('--profile',choices=('de-2026','gb-2026','ie-2026','mt-2026'),default='de-2026')
    arg=parser.parse_args()
    if os.uname().sysname!='Darwin':
        raise RuntimeError('This offscreen witness is for the native macOS QA app only')
    country=arg.profile[:2].upper()
    currency='GBP' if country=='GB' else 'EUR'
    capture='LEDGER_CAMT053_'+('' if country=='DE' else country+'_')+'UI_FIXTURE'
    controls=ids(arg.header)
    proof=arg.proof.resolve();proof.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='ledger-camt053-offscreen-') as name:
        d=Path(name);home=d/'home';home.mkdir();book=d/'book';book.mkdir()
        target=book/'infobase.xml';fixture=d/'statement.xml'
        if arg.posted:
            subprocess.run([str(arg.test_binary.resolve())],cwd=ROOT,
                           env={**os.environ,'LEDGER_BANK_MATCH_CAPTURE_DIR':str(d)},check=True,timeout=60)
            target.write_bytes((d/(arg.profile+'-match-book.xml')).read_bytes())
            fixture=d/(arg.profile+'-match-statement.xml')
        else:
            subprocess.run([str(arg.test_binary.resolve())],cwd=ROOT,
                           env={**os.environ,capture:str(fixture)},check=True,timeout=60)
            iban=ElementTree.parse(fixture).findtext('.//{*}Acct/{*}Id/{*}IBAN')
            assert iban and iban.startswith(country)
            if arg.synthetic_book:
                target.write_bytes(arg.synthetic_book.read_bytes())
                accounts=ElementTree.parse(target).findall('./bank_accounts/*')
                assert len(accounts)==1 and accounts[0].get('number')==iban
            else:
                target.write_text(f'<ib orion-version="11"><organizations><organization id="1" name="Synthetic UI preview" country_code="{country}"/></organizations><bank_accounts><bank_account id="1" organization_id="1" number="{iban}"/></bank_accounts></ib>')
        env=dict(os.environ,HOME=str(home),CFFIXED_USER_HOME=str(home),XDG_CONFIG_HOME=str(home))
        p=port();logpath=proof/'synthetic-native.log'
        with logpath.open('wb') as log:
            proc=subprocess.Popen([str(arg.app.resolve()),'--offscreen','-rc',str(p),'--config',arg.profile,'--lang','en','--data',str(book),'--no-assistant'],cwd=ROOT,env=env,stdout=log,stderr=log)
            try:
                def command(s):return rc(p,s,timeout=15)
                def window(title):
                    end=time.monotonic()+60;last=''
                    while time.monotonic()<end and proc.poll() is None:
                        try:
                            last=command('list_windows')
                            if title in last:return
                        except (ConnectionError,OSError) as exc:last=repr(exc)
                        time.sleep(.15)
                    raise RuntimeError(f'Missing native window {title}: {last[:250]} / {proc.poll()}')
                def click(ctrl,title):
                    command('click_ctrl %d %s'%(controls[ctrl] if isinstance(ctrl,str) else ctrl,title))
                    time.sleep(.2)
                window('Home')
                original=target.read_bytes();statement=fixture.read_bytes()
                command('key 66 9') # Command+Shift+B, generated native menu accelerator.
                window('Open File')
                click(8,'Open File') # Cancel
                time.sleep(.3)
                assert 'Bank Statement Preview' not in command('list_windows')
                assert target.read_bytes()==original and fixture.read_bytes()==statement
                command('key 66 9')
                window('Open File')
                click(5,'Open File');command('type '+str(fixture));time.sleep(.4)
                assert str(fixture) in command('get_text 5 Open File')
                click(7,'Open File')
                window('Bank Statement Preview')
                summary=command('get_text %d Bank Statement Preview'%controls['ID_CAMT053_PREVIEW_SUMMARY'])
                if arg.posted:
                    assert 'QA-POSTED' in summary and currency in summary and 'Bank Ledger match' in summary,summary
                    # RC get_text returns the control title. The C fixture reads
                    # the MultiEdit buffer via edGetText to verify posting IDs.
                else:
                    assert 'QA-STATEMENT' in summary and currency in summary and '3 booked entries' in summary,summary
                take_shot(p,proof/'bank-statement-preview.png')
                click('ID_CAMT053_PREVIEW_CLOSE','Bank Statement Preview')
                time.sleep(.3)
                assert 'Bank Statement Preview' not in command('list_windows')
                assert target.read_bytes()==original and fixture.read_bytes()==statement
                print('Actual native menu accelerator → Open File cancel → select XML → read-only preview → Close; source and QA book byte-identical.',flush=True)
            finally:
                if proc.poll() is None:
                    try:rc(p,'stop');proc.wait(timeout=4)
                    except (OSError,ConnectionError,RuntimeError,subprocess.TimeoutExpired):
                        proc.terminate();proc.wait(timeout=5)
if __name__=='__main__':main()
