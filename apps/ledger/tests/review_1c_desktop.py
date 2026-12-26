"""Drive the actual standalone app and its Orion file picker with bundled synthetic
fixtures only. Give it a built/signed executable and its matching generated header.
The renderer is offscreen; RC accepts loopback connections only. No account needed.
"""
import argparse, os, re, shutil, socket, subprocess, sys, tempfile, time
from pathlib import Path
import xml.etree.ElementTree as ET

ROOT=Path(__file__).resolve().parents[3]
FIX=ROOT/'apps/ledger/tests'
def ids(header):
    return {k:1000+int(v) for k,v in re.findall(r'#define (ID_[A-Z0-9_]+) \(ID_CONTROL_BASE \+ (\d+)\)',header.read_text())}
def port():
    with socket.socket() as s:
        s.bind(('127.0.0.1',0))
        return s.getsockname()[1]
def rc(p,cmd,*,timeout=4):
    with socket.create_connection(('127.0.0.1',p),min(3,timeout)) as s:
        s.settimeout(timeout);s.sendall(cmd.encode()+b'\n')
        b=b''
        while not b.endswith((b'ok\n',b'err\n')) and not b.startswith(b'err') and len(b)<32768:
            packet=s.recv(4096)
            if not packet:break
            b+=packet
        a=b.decode()
        if 'err ' in a:raise RuntimeError('UI action failed: '+cmd[:50]+' '+a[:120])
        if not b.endswith(b'ok\n'):raise ConnectionError('Incomplete UI reply: '+cmd[:50])
        return a
def wait(proc,cmd,p,expected):
    deadline=time.monotonic()+15
    a=''
    while time.monotonic()<deadline and proc.poll() is None:
        try:
            a=rc(p,cmd)
            if expected in a:return a
        except (ConnectionError,OSError):pass
        time.sleep(.10)
    raise RuntimeError(f'Native window missing: {expected!r}; last={a[:300]} exit={proc.poll()}')
def take_shot(p,dest):
    rc(p,'screenshot '+str(dest));end=time.monotonic()+8
    footer=b'\x00\x00\x00\x00IEND\xaeB`\x82'
    while time.monotonic()<end:
        if dest.is_file() and dest.read_bytes().endswith(footer):return
        time.sleep(.10)
    raise RuntimeError("Renderer did not finish its PNG")
def counts(book):
    root=ET.parse(book).getroot()
    return {t.tag:len(list(t)) for t in root}
def fingerprint(book):
    # Ignore incidental XML whitespace. The book before/after cancelling must be financially identical.
    root=ET.parse(book).getroot()
    return {table.tag: [(row.tag,sorted(row.attrib.items())) for row in table] for table in root}
def scenario(app,header,d,proof=None):
    controls=ids(header); book=d/'book';book.mkdir();home=d/'home';home.mkdir()
    target=book/'infobase.xml'
    target.write_text('<ib orion-version="8"><organizations><organization id="1" country_code="RU" name="Synthetic review only"/></organizations></ib>')
    baseenv=dict(os.environ,HOME=str(home),CFFIXED_USER_HOME=str(home),XDG_CONFIG_HOME=str(home))
    evidence=[];p=port()
    def run(kind,action,replaced=False):
        stage=kind=='stage'
        fixture=FIX/('fixtures/onecd/stage_documents.xml' if stage else 'enterprisedata_sample.xml')
        path=d/('review-stage.xml' if stage else 'review-exchange.xml')
        shutil.copyfile(fixture,path)
        args=[str(app),'--offscreen','-rc',str(p),'--config','ru-2026','--lang','en','--data',str(book),'--no-assistant','--import-1c']
        logfile=d/'application.log'
        with logfile.open('ab') as log:
            proc=subprocess.Popen(args,env=baseenv,cwd=d,stdout=log,stderr=log)
            try:
                def window(s):return wait(proc,'list_windows',p,s)
                def click(key,title):return rc(p,'click_ctrl %d %s'%(controls[key] if isinstance(key,str) else key,title))
                def text(key):return rc(p,'get_text %d Review 1C import'%controls['ID_ONE_C_REVIEW_'+key])
                window('Import from 1C')
                click('ID_ONE_C_SOURCE_'+('STAGE' if stage else 'EXCHANGE'),'Import from 1C')
                window('Open File')
                if action=='picker-cancel':
                    before=fingerprint(target);click(8,'Open File');time.sleep(.35)
                    assert before==fingerprint(target);return
                click(5,'Open File');rc(p,'type '+str(path));time.sleep(.18);click(7,'Open File')
                window('Review 1C import')
                # An imported organization may legitimately change the destination display name.
                org=ET.parse(target).find('./organizations/organization[@id="1"]').get('name')
                assert path.name in text('FILE') and 'ru-2026' in text('TARGET') and org in text('TARGET'),[text('FILE'),text('TARGET'),org]
                assert ('1CD staging' if stage else 'EnterpriseData') in text('FORMAT')
                details=[text(k).splitlines()[0] for k in ('FILE','TARGET','FORMAT','COUNTS','DETAIL')]
                if stage:assert 'synthetic.1CD' in details[-1]
                if proof and action=='cancel':
                    take_shot(p,proof/(kind+'-review.png'))
                before=fingerprint(target)
                if replaced:path.write_text('<not-a-ledger-import/>')
                if action=='cancel':
                    click('ID_ONE_C_REVIEW_CANCEL','Review 1C import');time.sleep(.35)
                    assert before==fingerprint(target)
                else:
                    click('ID_ONE_C_REVIEW_COMMIT','Review 1C import')
                    window('Import from 1C');click(2,'Import from 1C');time.sleep(.35)
                evidence.append([kind,action,details,counts(target)])
            finally:
                if proc.poll() is None:
                    try:rc(p,'stop');proc.wait(timeout=3)
                    except (OSError,RuntimeError,subprocess.TimeoutExpired):proc.terminate();proc.wait(timeout=4)
    for k in ('exchange','stage'):
        run(k,'picker-cancel'); run(k,'cancel')
        run(k,'commit',True)
        a=counts(target)
        assert a.get('documents',0)>0 and a.get('entries',0)>0,a
        run(k,'commit');b=counts(target)
        for t in ('documents','entries','accounts','counterparties','items','import_sources'):
            assert a.get(t,0)==b.get(t,0),(k,t,a,b)
    # A new process reopened the same book for every action. Check the exact
    # known combined staged/exchange synthetic fixture cardinalities.
    run('exchange','picker-cancel')  # independently reopen the last staged save
    final=counts(target)
    assert final['documents']==5 and final['entries']==11 and final['import_sources']==19,final
    # Reopen through the signed app's ordinary journal, not a derived report.
    # Ctrl+1 (Cmd+1 on Mac) opens Journal. Select the second row: the staged purchase.
    # RC issues the same mouse/keyboard events as a person, all in the hidden surface.
    root=ET.parse(target);purchase=root.find('./documents/document[@number="0000-000001"]')
    details=root.findall('./import_document_details/import_document_detail')
    assert purchase is not None and any(r.get('document_id')==purchase.get('id') for r in details)
    args=[str(app),'--offscreen','-rc',str(p),'--config','ru-2026','--lang','en','--data',str(book),'--no-assistant']
    with (d/'application.log').open('ab') as log:
        proc=subprocess.Popen(args,env=baseenv,cwd=d,stdout=log,stderr=log)
        try:
            t='Document Journal'
            wait(proc,'list_windows',p,'Home');rc(p,'key 49 '+('8' if sys.platform=='darwin' else '2'))
            wait(proc,'list_windows',p,t)
            rect=rc(p,'get_ctrl_rect %d %s'%(controls['ID_JOURNAL_PAGE_DOCUMENTS'],t)).splitlines()[0].split()[1:]
            x,y,w,h=map(int,rect)
            rc(p,'click %d %d'%(x+98,y+34));time.sleep(.12);rc(p,'key 129');time.sleep(.12);rc(p,'key 13')
            wins=wait(proc,'list_windows',p,'0000-000001')
            title=next(q.split(' ',5)[5] for q in wins.splitlines() if q.startswith('window') and '0000-000001' in q)
            value=rc(p,'get_text %d %s'%(controls['ID_IMPORTED_DOCUMENT_PAYMENT_REFERENCE'],title))
            assert 'Оплата по договору аренды № 15' in value,value
            rect=rc(p,'get_ctrl_rect %d %s'%(controls['ID_IMPORTED_DOCUMENT_HISTORY'],title)).splitlines()[0].split()[1:]
            x,y,w,h=map(int,rect)
            rc(p,'click %d %d'%(x+210,y+13));time.sleep(.2)
            # Hidden panels refuse clicks. This verifies the actual source-data table is active.
            rc(p,'click_ctrl %d %s'%(controls['ID_IMPORTED_DOCUMENT_DETAILS'],title))
            if proof:take_shot(p,proof/'source-details.png')
        finally:
            if proc.poll() is None:proc.terminate();proc.wait(timeout=4)
    return evidence
if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--app',type=Path,required=True);a.add_argument('--header',type=Path,required=True);a.add_argument('--evidence-dir',type=Path,help='new private directory for synthetic screenshots');args=a.parse_args()
    proof=args.evidence_dir.resolve() if args.evidence_dir else None
    if proof:proof.mkdir(mode=0o700,parents=False,exist_ok=False)
    with tempfile.TemporaryDirectory(prefix='ledger-review-fixture-') as tmp:
        result=scenario(args.app.resolve(),args.header.resolve(),Path(tmp),proof)
        for kind,action,details,cs in result:print(kind,action,*details,cs.get('documents',0),cs.get('entries',0),sep=' | ')
