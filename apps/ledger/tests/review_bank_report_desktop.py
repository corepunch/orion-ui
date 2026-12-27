"""Offscreen native five-country report chooser and export on disposable QA books.
The ordinary native fixture authors exact GL evidence. No live cloud or user data.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time
from review_1c_desktop import ids, port, rc, take_shot

ROOT=Path(__file__).resolve().parents[3]

def review(arg,fixtures,cc):
    p=port();controls=ids(arg.header);dest=arg.proof/f'{cc}.html'
    with tempfile.TemporaryDirectory(prefix='ledger-bank-view-') as name:
        d=Path(name);home=d/'home';home.mkdir();book=d/'book';book.mkdir()
        fixture=fixtures/f'{cc}-2026.xml';target=book/'infobase.xml';target.write_bytes(fixture.read_bytes())
        env=dict(os.environ,HOME=str(home),CFFIXED_USER_HOME=str(home),XDG_CONFIG_HOME=str(home))
        with (arg.proof/f'{cc}.log').open('wb') as log:
            proc=subprocess.Popen([str(arg.app),'--offscreen','-rc',str(p),'--config',cc+'-2026','--lang','en','--data',str(book),'--no-assistant'],cwd=ROOT,env=env,stdout=log,stderr=log)
            def command(s):return rc(p,s,timeout=12)
            def wait(title):
                end=time.monotonic()+35;last=''
                while time.monotonic()<end and proc.poll() is None:
                    try:
                        last=command('list_windows')
                        if title in last:return
                    except (ConnectionError,OSError) as exc:last=repr(exc)
                    time.sleep(.15)
                raise RuntimeError(f'{title} missing {last[:250]} {proc.poll()}')
            def click(ctrl,title):
                command(f'click_ctrl {controls[ctrl] if isinstance(ctrl,str) else ctrl} {title}');time.sleep(.2)
            def shot(name):take_shot(p,arg.proof/f'{cc}-{name}.png')
            try:
                wait('Home');initial=target.read_bytes()
                assert initial==fixture.read_bytes(),'startup rewrote synthetic book'
                command('key 57 8');wait('Reports');time.sleep(.2)
                label=command(f'get_text {controls["ID_REPORTS_PAGE_CASH_BOOK"]} Reports')
                assert ('Cash Book' if cc=='de' else 'Bank Ledger') in label,label
                shot('reports');command('key 80 9');wait('Select Print Form')
                x,y,w,h=map(int,command(f'get_ctrl_rect {controls["ID_SELECT_PRINT_FORM_FORMS"]} Select Print Form').splitlines()[0].split()[1:])
                # Actual ordered report rows: six for DE, four for each other
                # country. The exact bank form is last. Verify chosen filename.
                command(f'click {x+65} {y+32+(5 if cc=="de" else 3)*21}');time.sleep(.2)
                shot('selected');click('ID_SELECT_PRINT_FORM_PRINT','Select Print Form');wait('Save File')
                current=command('get_text 5 Save File').splitlines()[0].removeprefix('text ')
                assert 'bank-ledger.html' in current,current
                click(5,'Save File')
                for _ in current:command('key 131 0')
                for _ in current:command('key 127 0')
                command('type '+str(dest));time.sleep(.1);assert str(dest) in command('get_text 5 Save File')
                click(7,'Save File');wait('Report Export');shot('saved')
                text=command('get_text 1 Report Export');assert 'Report saved. The book has not changed.' in text,text
                click(2,'Report Export');assert dest.is_file() and target.read_bytes()==initial
                html=dest.read_text();assert 'Bank Ledger' in html and f'id="closing">'+('40.01' if cc=='de' else '29.94')+'</td>' in html
                print(cc,'actual Reports → export bank HTML + byte-identical fixture',flush=True)
            finally:
                if proc.poll() is None:
                    try:command('stop');proc.wait(timeout=5)
                    except (OSError,ConnectionError,RuntimeError,subprocess.TimeoutExpired):proc.terminate();proc.wait(timeout=5)

def main():
    a=argparse.ArgumentParser(description=__doc__)
    a.add_argument('--app',type=Path,required=True);a.add_argument('--test-binary',type=Path,required=True)
    a.add_argument('--header',type=Path,required=True);a.add_argument('--proof',type=Path,required=True)
    arg=a.parse_args()
    if os.uname().sysname!='Darwin':raise RuntimeError('Native Mac QA witness only')
    arg.app=arg.app.resolve();arg.test_binary=arg.test_binary.resolve();arg.header=arg.header.resolve();arg.proof=arg.proof.resolve()
    if arg.app.name!='ledger-qa':raise RuntimeError('Use the explicit non-distribution ledger-qa binary')
    arg.proof.mkdir(parents=True,exist_ok=False)
    with tempfile.TemporaryDirectory(prefix='ledger-bank-fixtures-') as name:
        fixtures=Path(name)
        subprocess.run([str(arg.test_binary)],cwd=ROOT,env={**os.environ,'LEDGER_BANK_REPORT_CAPTURE_DIR':name},check=True,timeout=80)
        for cc in ('de','gb','ie','nz','mt'):review(arg,fixtures,cc)
if __name__=='__main__':main()
