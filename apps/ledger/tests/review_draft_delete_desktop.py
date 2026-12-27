"""Actual native GB document-line/draft delete UI using disposable captured native fixture.
Run only with ledger-qa and disposable data, offscreen by default. Hosted Mac CI
explicitly uses its isolated virtual desktop; never run visible on a user Mac.
"""
import argparse
import os
import re
from pathlib import Path
import tempfile
import time
import subprocess
import xml.etree.ElementTree as ET
from review_1c_desktop import ids,port,rc

ROOT=Path(__file__).resolve().parents[3]

def rows(path):
    tree=ET.parse(path).getroot()
    return {t.tag:[dict(r.attrib) for r in t] for t in tree}

def main():
    a=argparse.ArgumentParser(description=__doc__)
    a.add_argument('--app',type=Path,required=True)
    a.add_argument('--header',type=Path,required=True)
    a.add_argument('--fixture',type=Path,required=True)
    a.add_argument('--proof',type=Path,required=True)
    a.add_argument('--visible',action='store_true',help='Use only on isolated hosted Mac CI desktop')
    arg=a.parse_args()
    if os.uname().sysname!='Darwin':raise RuntimeError('Native Mac QA witness only')
    if arg.visible and os.environ.get('GITHUB_ACTIONS')!='true':
        raise RuntimeError('Visible witness is restricted to hosted CI')
    controls=ids(arg.header)
    delete_id=2000+int(re.search(r'#define ID_DOC_DELETE \(ID_COMMAND_BASE \+ (\d+)\)',arg.header.read_text())[1])
    proof=arg.proof.resolve();proof.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='ledger-draft-ui-') as name:
        d=Path(name);home=d/'home';home.mkdir();book=d/'book';book.mkdir();target=book/'infobase.xml'
        target.write_bytes(arg.fixture.read_bytes());before=rows(target)
        draft=next(r for r in before['documents'] if r.get('posted','0')=='0')
        assert len(before['documents'])==2 and draft['total_minor']=='3908'
        draftid=draft['id'];number=draft['number']
        historic={t:before[t] for t in ('entries','posting_revisions','revision_entries','revision_lines')}
        env=dict(os.environ,HOME=str(home),CFFIXED_USER_HOME=str(home),XDG_CONFIG_HOME=str(home))
        for stage in (0,1):
            p=port()
            with (proof/'native.log').open('ab') as log:
                flags=[] if arg.visible else ['--offscreen']
                proc=subprocess.Popen([str(arg.app.resolve()),*flags,'-rc',str(p),'--config','gb-2026','--lang','en','--data',str(book),'--no-assistant'],cwd=ROOT,env=env,stdout=log,stderr=log)
                try:
                    def command(s,timeout=15):return rc(p,s,timeout=timeout)
                    def window(title):
                        end=time.monotonic()+(75 if arg.visible else 20);last='';error=''
                        while time.monotonic()<end and proc.poll() is None:
                            try:
                                last=command('list_windows',max(.1,min(10,end-time.monotonic())))
                                if title in last:return last
                            except OSError as exc:error=repr(exc)
                            except RuntimeError as exc:
                                if 'err no query handler' not in str(exc):raise
                                error=repr(exc)
                            time.sleep(.1)
                        raise RuntimeError(f'Native window missing: {title!r}; last={last[:300]} socket={error} exit={proc.poll()}')
                    def take_shot(p,dest):
                        pending=dest.with_name('.'+dest.stem+'.pending.png')
                        pending.unlink(missing_ok=True);dest.unlink(missing_ok=True)
                        command('screenshot '+str(pending))
                        end=time.monotonic()+(60 if arg.visible else 10)
                        footer=b'\x00\x00\x00\x00IEND\xaeB`\x82'
                        while time.monotonic()<end and proc.poll() is None:
                            if pending.is_file() and pending.stat().st_size>=len(footer):
                                with pending.open('rb') as image:
                                    image.seek(-len(footer),os.SEEK_END)
                                    if image.read()==footer:
                                        pending.replace(dest);return
                            time.sleep(.1)
                        pending.unlink(missing_ok=True)
                        raise RuntimeError(f'Native renderer did not finish {dest.name}')
                    def click(key,title):
                        command('click_ctrl %d %s'%(controls[key] if isinstance(key,str) else key,title));time.sleep(.2)
                    def row(key,title,index):
                        x,y,w,h=map(int,command('get_ctrl_rect %d %s'%(controls[key],title)).splitlines()[0].split()[1:])
                        command(f'click {x+70} {y+32+index*24}');time.sleep(.2)
                    window('Home')
                    command('key 49 8');window('Document Journal')
                    # Native journal date ascending, draft is second row.
                    row('ID_JOURNAL_PAGE_DOCUMENTS','Document Journal',1)
                    if stage==0:
                        command('key 13')
                        opened=window(number)
                        title=next(s.split(' ',5)[5] for s in opened.splitlines() if s.startswith('window ') and number in s)
                        assert '39.08' in command('get_text %d %s'%(controls['ID_DOCUMENT_TOTAL'],title))
                        take_shot(p,proof/'before-line-delete.png')
                        row('ID_DOCUMENT_LINES',title,1);click('ID_DOCUMENT_DELETE_LINE',title)
                        window('Delete');click(3,'Delete')
                        assert '27.07' in command('get_text %d %s'%(controls['ID_DOCUMENT_TOTAL'],title))
                        take_shot(p,proof/'after-line-delete.png')
                        click('ID_DOCUMENT_SAVE',title)
                        click('ID_DOCUMENT_CANCEL',title);window('Document Journal')
                    else:
                        # Verify target selection via opening exact draft then close untouched.
                        command('key 13');opened=window(number)
                        title=next(s.split(' ',5)[5] for s in opened.splitlines() if s.startswith('window ') and number in s)
                        assert '27.07' in command('get_text %d %s'%(controls['ID_DOCUMENT_TOTAL'],title))
                        click('ID_DOCUMENT_CANCEL',title);window('Document Journal')
                        # Menu/Ribbon command id is generated separately from form controls.
                        row('ID_JOURNAL_PAGE_DOCUMENTS','Document Journal',1)
                        click(delete_id,'Document Journal');window('Delete Document');take_shot(p,proof/'confirm-draft-delete.png')
                        click(3,'Delete Document');window('Document Journal')
                        take_shot(p,proof/'after-draft-delete.png')
                        row('ID_JOURNAL_PAGE_DOCUMENTS','Document Journal',0)
                        click(delete_id,'Document Journal');window('Delete Document')
                        assert 'Posted documents cannot be deleted.' in command('get_text 1 Delete Document')
                        take_shot(p,proof/'posted-delete-refused.png')
                        click(2,'Delete Document');window('Document Journal')
                    command('stop');proc.wait(timeout=8)
                finally:
                    if proc.poll() is None:proc.terminate();proc.wait(timeout=5)
            saved=rows(target)
            assert all(saved[t]==original for t,original in historic.items())
            if stage==0:
                current=next(r for r in saved['documents'] if r['id']==draftid)
                assert current['total_minor']=='2707' and current.get('posted','0')=='0'
                assert len([r for r in saved['doc_lines'] if r['document_id']==draftid])==1
            else:
                assert not any(r['id']==draftid for r in saved['documents'])
                assert not any(r['document_id']==draftid for r in saved['doc_lines'])
                assert len(saved['documents'])==1 and len(saved['doc_lines'])==1
        print('Actual native draft-line Delete → confirm → Write → fresh reopen → complete draft Delete; prior posted evidence exact.',flush=True)
if __name__=='__main__':main()
