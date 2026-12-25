"""Reproduce the legacy-priced draft in Ledger's real journal without touching user data."""
import argparse, os, subprocess, sys, tempfile, time
from pathlib import Path
import xml.etree.ElementTree as ET
from review_1c_desktop import FIX, ids, port, rc, wait, take_shot

def run(app,header,d,evidence):
    home=d/'home';book=d/'book';home.mkdir();book.mkdir()
    target=book/'infobase.xml';tree=ET.parse(FIX/'fixtures/legacy-goods-totals.xml')
    for row in list(tree.find('documents')):
        if row.get('id')!='1':tree.find('documents').remove(row)
    for row in list(tree.find('doc_lines')):
        if row.get('document_id')!='1':tree.find('doc_lines').remove(row)
    tree.find('entries').clear();tree.write(target,encoding='utf-8')
    env=dict(os.environ,HOME=str(home),CFFIXED_USER_HOME=str(home),XDG_CONFIG_HOME=str(home))
    p=port();controls=ids(header);mods=8 if sys.platform=='darwin' else 2
    for attempt in range(2):
        with (d/'app.log').open('ab') as log:
            proc=subprocess.Popen([str(app),'--offscreen','-rc',str(p),'--config','ru-2026','--lang','en','--data',str(book),'--no-assistant'],cwd=d,env=env,stdout=log,stderr=log)
            try:
                wait(proc,'list_windows',p,'Home');rc(p,f'key 49 {mods}');wait(proc,'list_windows',p,'Document Journal')
                x,y,w,h=map(int,rc(p,f'get_ctrl_rect {controls["ID_JOURNAL_PAGE_DOCUMENTS"]} Document Journal').splitlines()[0].split()[1:])
                rc(p,f'click {x+60} {y+32}');time.sleep(.12);rc(p,'key 129');time.sleep(.12);rc(p,'key 143')
                wait(proc,'list_windows',p,'Posting Failed')
                if evidence and attempt==0:take_shot(p,evidence/'rejected-basis.png')
                assert 'no stored posting amount' in rc(p,'get_text 1 Posting Failed')
                rc(p,'click_ctrl 2 Posting Failed');time.sleep(.18);rc(p,'stop');proc.wait(timeout=8)
                saved=ET.parse(target).getroot()
                assert saved.find('documents')[0].get('posted','0')=='0' and not list(saved.find('entries'))
                hist=saved.find('posting_revisions');assert hist is None or len(hist)==0
                line=saved.find('doc_lines')[0];assert float(line.get('quantity'))==10 and float(line.get('price'))==10 and float(line.get('amount','0'))==0
            finally:
                if proc.poll() is None:proc.terminate();proc.wait(timeout=4)
    print('Native journal refused both attempts before/after process restart; no postings, revisions or guessed amount.')

if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--app',type=Path,required=True);a.add_argument('--header',type=Path,required=True);a.add_argument('--evidence-dir',type=Path);args=a.parse_args()
    evidence=args.evidence_dir.resolve() if args.evidence_dir else None
    if evidence:evidence.mkdir(parents=False,exist_ok=False,mode=0o700)
    with tempfile.TemporaryDirectory(prefix='ledger-original-review-') as tmp:run(args.app.resolve(),args.header.resolve(),Path(tmp),evidence)
