"""Actual native UI issue and reopen/export, on a fresh synthetic exact posting."""
import argparse
import base64
import concurrent.futures
import hashlib
import os
from pathlib import Path
import subprocess
import shutil
import tempfile
import time
import xml.etree.ElementTree as ET
from review_1c_desktop import ids, port, rc, take_shot

ROOT=Path(__file__).resolve().parents[3]

def scenario(app,header,checker,folder,proof,visible=False):
    home=folder/'home';home.mkdir()
    book=folder/'book';book.mkdir()
    target=book/'infobase.xml'
    subprocess.run([str(checker),'--prepare-original-ui',str(book)],cwd=ROOT,check=True)
    parsed=ET.parse(target).getroot()
    assert parsed.get('orion-version')=='9' and parsed.find('issued_originals') is None
    invoice=parsed.find('./documents/document[@number="QA-ORIGINAL-01"]')
    assert invoice is not None and invoice.get('posted')=='1'
    controls=ids(header);docid=invoice.get('id')
    env=dict(os.environ,HOME=str(home),CFFIXED_USER_HOME=str(home),XDG_CONFIG_HOME=str(home))
    p=port()
    def interact(stage):
        destination=folder/('first-original.html', 're-export.html', 'recovered-original.html')[stage]
        with (folder/'app.log').open('ab') as log:
            # Hosted runners own their visible virtual desktop. Offscreen stays
            # the default when an operator explicitly runs this on a local Mac.
            flags=['--offscreen'] if os.uname().sysname=='Darwin' and not visible else []
            if stage==2:flags.append('--restore-backup')
            proc=subprocess.Popen([str(app),*flags,'-rc',str(p),'--config','de-2026','--lang','en','--data',str(book),'--no-assistant'],cwd=ROOT,env=env,stdout=log,stderr=log)
            try:
                linux=os.uname().sysname=='Linux'
                def command(s):
                    if not linux:return rc(p,s)
                    # Linux may be sleeping in the native X11 wait loop after
                    # the initial paint. Mouse motion wakes the actual event
                    # loop so the *read-only* RC query is processed.
                    with concurrent.futures.ThreadPoolExecutor(max_workers=1) as pool:
                        pending=pool.submit(rc,p,s);direction=1
                        while not pending.done():
                            subprocess.run(['xdotool','mousemove_relative','--',str(direction),'0'],check=True)
                            direction=-direction;time.sleep(.12)
                        return pending.result()
                def window(title):
                    end=time.monotonic()+(15 if linux else 45);last='';error=''
                    while time.monotonic()<end and proc.poll() is None:
                        try:
                            last=command('list_windows')
                            if title in last:return last
                        except (ConnectionError,OSError) as exc:error=repr(exc)
                        time.sleep(.1)
                    raise RuntimeError(f'Native window missing: {title}; last={last[:300]} socket={error} exit={proc.poll()}')
                def await_text(cid,title,expected,*,contains=False):
                    # RC queries and XTest input share the real UI event queue;
                    # wait for the observed control state, never assume that the
                    # last queued key completed after a fixed delay.
                    end=time.monotonic()+8;last=''
                    while time.monotonic()<end and proc.poll() is None:
                        last=command('get_text %d %s'%(cid,title)).splitlines()[0]
                        if (expected in last if contains else last==expected):return last
                        time.sleep(.10)
                    raise AssertionError(f'Native text in {title}: expected {expected!r}, saw {last!r}')
                def shot(path):
                    if not linux:return take_shot(p,path)
                    # The EGL presentation surface supplies an actual renderer
                    # capture; the Xvfb desktop's root pixels are not that surface.
                    command('screenshot '+str(path));end=time.monotonic()+8;direction=1
                    footer=b'\x00\x00\x00\x00IEND\xaeB`\x82'
                    while time.monotonic()<end:
                        if path.is_file() and path.read_bytes().endswith(footer):return
                        subprocess.run(['xdotool','mousemove_relative','--',str(direction),'0'],check=True)
                        direction=-direction;time.sleep(.12)
                    raise RuntimeError('Native renderer did not finish its screenshot')
                # The Linux RC event injector can block the X11 application
                # dispatch. Read the actual control tree and use XTest input
                # on the private Xvfb display, exactly like a real mouse/key.
                def click_xy(x,y):
                    if linux:subprocess.run(['xdotool','mousemove',str(x),str(y),'click','1'],check=True)
                    else:command('click %d %d'%(x,y))
                    time.sleep(.15)
                def click(ctrl,title):
                    cid=controls[ctrl] if isinstance(ctrl,str) else ctrl
                    if linux:
                        rect=command('get_ctrl_rect %d %s'%(cid,title)).splitlines()[0].split()[1:]
                        x,y,w,h=map(int,rect);click_xy(x+w//2,y+h//2)
                    else:command('click_ctrl %d %s'%(cid,title));time.sleep(.12)
                def key(n):
                    if linux:
                        name={13:'Return',127:'BackSpace',131:'Right',129:'Down'}[n]
                        subprocess.run(['xdotool','key','--clearmodifiers',name],check=True)
                    else:command('key %d 0'%n)
                def type_text(text):
                    if linux:subprocess.run(['xdotool','type','--clearmodifiers','--delay','8',text],check=True)
                    else:command('type '+text)
                window('Home')
                shot(proof/('00-home.png' if stage==0 else '00-home-reopen.png'))
                # The screenshot confirms the target is the first recent
                # document, created on the latest date by native posting.
                rect=command('get_ctrl_rect %d Home'%controls['ID_HOME_PAGE_RECENT']).splitlines()[0].split()[1:]
                x,y,w,h=map(int,rect);click_xy(x+80,y+12)
                opened=window('QA-ORIGINAL-01')
                title=next(s.split(' ',5)[5] for s in opened.splitlines() if s.startswith('window ') and 'QA-ORIGINAL-01' in s)
                click('ID_DOCUMENT_ORIGINAL',title)
                if stage==0:
                    window('Select Print Form')
                    # The verified first form is the ordinary HTML invoice.
                    rect=command('get_ctrl_rect %d Select Print Form'%controls['ID_SELECT_PRINT_FORM_FORMS']).splitlines()[0].split()[1:]
                    x,y,w,h=map(int,rect);click_xy(x+55,y+32)
                    click('ID_SELECT_PRINT_FORM_PRINT','Select Print Form')
                    window('Issue Original')
                    shot(proof/'01-confirm-issue.png')
                    click(3,'Issue Original')
                window('Export Issued Original')
                shot(proof/('02-issued.png', '04b-reopened-original.png', '08-recovered-original.png')[stage])
                click(2,'Export Issued Original')
                window('Save File')
                def enter_path(path):
                    current=command('get_text 5 Save File').splitlines()[0].removeprefix('text ')
                    click(5,'Save File')
                    # TextBox has native arrow/backspace editing but does not
                    # implement End. Move its actual cursor through the old text.
                    for _ in current:key(131)
                    for _ in current:key(127)
                    await_text(5,'Save File','text ')
                    type_text(str(path));await_text(5,'Save File','text '+str(path))
                if stage==1:
                    existing=folder/'first-original.html';existing_bytes=existing.read_bytes();book_before=target.read_bytes()
                    enter_path(existing);click(7,'Save File')
                    window('Confirm Save As')
                    await_text(1,'Confirm Save As','existing files are never replaced',contains=True)
                    shot(proof/'05-existing-file-refused.png');click(2,'Confirm Save As')
                    window('Save File');assert existing.read_bytes()==existing_bytes and target.read_bytes()==book_before
                enter_path(destination)
                shot(proof/('03-export-picker.png', '06-reexport-picker.png', '09-recovery-picker.png')[stage])
                click(7,'Save File')
                window('Export Issued Original')
                await_text(1,'Export Issued Original','Original exported. The book has not changed.',contains=True)
                shot(proof/('04-exported.png', '07-reexported.png', '10-recovery-exported.png')[stage])
                click(2,'Export Issued Original')
                assert destination.is_file(),"native original was not exported"
                # Both the archive and export are already durable. Test a new actual
                # process rather than reusing any UI or in-memory archive.
                if linux:proc.terminate();proc.wait(timeout=10)
                else:command('stop');proc.wait(timeout=10)
                return destination.read_bytes()
            except Exception:
                if proc.poll() is None:
                    try:shot(proof/('failure-%d.png'%stage))
                    except Exception:pass
                    # On the hosted Mac, diagnose only this synthetic test
                    # process's native startup/event loop. No user process.
                    if visible and not linux:
                        try:subprocess.run(['/usr/bin/sample',str(proc.pid),'1','1','-file',str(proof/('failure-%d.sample.txt'%stage))],check=False,timeout=12)
                        except (OSError,subprocess.TimeoutExpired):pass
                raise
            finally:
                if proc.poll() is None:proc.terminate();proc.wait(timeout=10)
    original=interact(0)
    root=ET.parse(target).getroot()
    assert root.get('orion-version')=='10'
    records=root.findall('./issued_originals/issued_original')
    assert len(records)==1 and records[0].get('document_id')==docid
    row=records[0]
    parts=sorted(root.findall('./issued_original_chunks/issued_original_chunk'),key=lambda r:int(r.get('ordinal')))
    retained=b''.join(base64.b64decode(r.get('data'),validate=True) for r in parts)
    assert retained==original and hashlib.sha256(original).hexdigest()==row.get('sha256')
    # Change only a master record after the first real issuance. No archived
    # bytes or posted document are edited in this disposable test.
    party=root.find('./counterparties/counterparty[@id="'+invoice.get('counterparty_id')+'"]')
    assert party is not None;party.set('name','Changed master after issuance')
    ET.ElementTree(root).write(target,encoding='utf-8',xml_declaration=True)
    assert interact(1)==original
    after=ET.parse(target).getroot()
    assert len(after.findall('./issued_originals/issued_original'))==1
    assert after.find('./issued_originals/issued_original').get('sha256')==row.get('sha256')
    recovered_snapshot=target.read_bytes()
    target.with_suffix('.xml.bak').write_bytes(recovered_snapshot)
    corrupt=b'<ib orion-version="10"><incomplete'
    target.write_bytes(corrupt)
    assert interact(2)==original
    assert target.read_bytes()==recovered_snapshot
    assert target.with_suffix('.xml.pre-restore').read_bytes()==corrupt
    print("Native UI: issue, reopen after a master edit and explicit backup recovery all exported identical retained bytes.")
    print(f"Synthetic retained output: {len(original)} bytes, SHA-256 {hashlib.sha256(original).hexdigest()}")

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--app',type=Path,required=True)
    p.add_argument('--header',type=Path,required=True)
    p.add_argument('--checker',type=Path,required=True)
    p.add_argument('--proof',type=Path,required=True)
    p.add_argument('--visible',action='store_true',help='Use the real visible window on an isolated hosted Mac only.')
    a=p.parse_args();a.proof=a.proof.resolve();a.proof.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='ledger-original-ui-') as name:
        folder=Path(name)
        try:scenario(a.app.resolve(),a.header.resolve(),a.checker.resolve(),folder,a.proof,a.visible)
        finally:
            if (folder/"app.log").exists():
                shutil.copyfile(folder/"app.log",a.proof/"synthetic-native.log")
                print((folder/"app.log").read_text(errors="replace")[-2000:])
if __name__=='__main__':main()
