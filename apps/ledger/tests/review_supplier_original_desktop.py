"""Actual Linux Ledger source picker → explicit review/cancel/retain → fresh reopen/export.
Synthetic externally supplied bytes only; no bank/provider service and no real books.
"""
import argparse
import concurrent.futures
import copy
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
import xml.etree.ElementTree as ET

from review_1c_desktop import ids, port, rc
from year_boundary_test import probe, ROOT

REPO = ROOT.parents[1]
SOURCE = ROOT/'tests/fixtures/de-supplier-original.xml'

def prepare(checker, folder):
    tree = ET.parse(ROOT/'share/configurations/de-2026/demo.xml')
    tree.find('organizations/organization').set('registration_kind','vat')
    seed = folder/'seed.xml'
    tree.write(seed,encoding='utf-8',xml_declaration=True)
    def consultancy(doc,lines,root):
        party=copy.deepcopy(root.find('counterparties/counterparty'))
        party.attrib.update(id='1002',name='Synthetic consultancy GmbH',vat_id='DE999111222',country_code='DE',registration_kind='vat')
        root.find('counterparties').append(party)
        item=copy.deepcopy(root.find('items/item'))
        item.attrib.update(id='1002',sku='QA-CONSULT',name='Synthetic hourly consultancy',kind='service',unit_id='4',vat_rate_id='1')
        root.find('items').append(item)
        doc.attrib.update(doc_type_id='16',number='EBR-0001',counterparty_id='1002',
                          supply_kind='de_consultancy',tax_scheme='ordinary',due_date=doc.get('date'),
                          comment='Retained supplier source QA-SUPPLIER-1')
        for line in lines[1:]:root.find('doc_lines').remove(line)
        lines[0].attrib.update(item_id='1002',vat_rate_id='1',quantity='1.500',price='13.37')
    result,witness=probe(checker,folder,'de-2026','2027-01-03','supplier-ui',consultancy,
                         base_book=seed,export_name='reference.xml')
    assert result['posted']==1 and result['exact_entries']==2 and result['total_minor']==2387
    book=folder/'book';book.mkdir()
    target=book/'infobase.xml';shutil.copyfile(witness/'reference.xml',target)
    return book,target

def scenario(app,header,checker,folder,proof):
    book,target=prepare(checker,folder)
    home=folder/'home';home.mkdir()
    env=dict(os.environ,HOME=str(home),CFFIXED_USER_HOME=str(home),XDG_CONFIG_HOME=str(home))
    controls=ids(header)
    def drive(reopen=False):
        p=port()
        with (folder/'app.log').open('ab') as log:
            proc=subprocess.Popen([str(app),'-rc',str(p),'--config','de-2026','--lang','en','--data',str(book),'--no-assistant'],cwd=REPO,env=env,stdout=log,stderr=log)
            try:
                def command(s):
                    with concurrent.futures.ThreadPoolExecutor(max_workers=1) as pool:
                        pending=pool.submit(rc,p,s,timeout=4);direction=1
                        while not pending.done():
                            subprocess.run(['xdotool','mousemove_relative','--',str(direction),'0'],check=True)
                            direction=-direction;time.sleep(.12)
                        return pending.result()
                def wait(title):
                    until=time.monotonic()+15;last=''
                    while time.monotonic()<until and proc.poll() is None:
                        try:
                            last=command('list_windows')
                            if title in last:return last
                        except (ConnectionError,OSError):pass
                        except RuntimeError as err:
                            if not str(err).rstrip().endswith('err no query handler'):raise
                        time.sleep(.1)
                    raise RuntimeError(f'Missing native window {title}: {last[:300]} exit={proc.poll()}')
                def click_xy(x,y):
                    subprocess.run(['xdotool','mousemove',str(x),str(y),'click','1'],check=True);time.sleep(.15)
                def rect(key,title):
                    cid=controls[key] if isinstance(key,str) else key
                    return tuple(map(int,command(f'get_ctrl_rect {cid} {title}').splitlines()[0].split()[1:]))
                def click(key,title):
                    x,y,w,h=rect(key,title);click_xy(x+w//2,y+h//2)
                def text(key,title):
                    return command(f'get_text {key} {title}').splitlines()[0]
                def await_text(key,title,contains):
                    end=time.monotonic()+8;last=''
                    while time.monotonic()<end:
                        last=command(f'get_text {key} {title}')
                        if contains in last:return
                        time.sleep(.1)
                    raise AssertionError((title,contains,last))
                def capture(name):
                    output=proof/name;command('screenshot '+str(output))
                    end=time.monotonic()+8;d=1
                    while time.monotonic()<end:
                        if output.is_file() and output.read_bytes().endswith(b'\x00\x00\x00\x00IEND\xaeB\x60\x82'):return
                        subprocess.run(['xdotool','mousemove_relative','--',str(d),'0'],check=True);d=-d;time.sleep(.12)
                    raise AssertionError('Native screenshot not written')
                def picker(path,title):
                    wait(title)
                    current=text(5,title).removeprefix('text ')
                    click(5,title)
                    for key in ('Right','BackSpace'):
                        for _ in current:subprocess.run(['xdotool','key','--clearmodifiers',key],check=True)
                    subprocess.run(['xdotool','type','--clearmodifiers','--delay','8',str(path)],check=True)
                    await_text(5,title,str(path))
                    click(7,title)
                wait('Home')
                x,y,w,h=rect('ID_HOME_PAGE_RECENT','Home');click_xy(x+80,y+12)
                wins=wait('EBR-0001')
                title=next(s.split(' ',5)[5] for s in wins.splitlines() if s.startswith('window ') and 'EBR-0001' in s)
                if reopen:
                    click('ID_DOCUMENT_SUPPLIER_ORIGINAL',title);wait('Supplier Source')
                    await_text(1,'Supplier Source','QA-SUPPLIER-1')
                    capture('04-reopened-original.png')
                    click(3,'Supplier Source')
                    dest=folder/'reopened-original.xml'
                    picker(dest,'Save File');wait('Supplier Source')
                    await_text(1,'Supplier Source','Supplier original exported.')
                    click(2,'Supplier Source')
                    assert dest.read_bytes()==SOURCE.read_bytes()
                else:
                    before=target.read_bytes()
                    for accept in (False,True):
                        click('ID_DOCUMENT_SUPPLIER_ORIGINAL',title);picker(SOURCE,'Open File')
                        wait('Supplier Source')
                        await_text(1,'Supplier Source','QA-SUPPLIER-1')
                        await_text(1,'Supplier Source',hashlib.sha256(SOURCE.read_bytes()).hexdigest())
                        capture('02-confirm-retain.png' if accept else '01-review-cancel.png')
                        click(3 if accept else 4,'Supplier Source')
                        if not accept:
                            time.sleep(.25);assert target.read_bytes()==before
                        else:
                            wait('Supplier Source');await_text(1,'Supplier Source','Supplier original retained.')
                            capture('03-retained.png');click(2,'Supplier Source')
                    current=ET.parse(target).getroot()
                    assert current.get('orion-version')=='11'
                    archived=current.find('supplier_originals/supplier_original')
                    assert archived is not None and archived.get('source_number')=='QA-SUPPLIER-1'
                    assert archived.get('sha256')==hashlib.sha256(SOURCE.read_bytes()).hexdigest()
                    assert len(current.findall('entries/entry[@document_id="1001"]'))==2
            finally:
                if proc.poll() is None:
                    proc.terminate();proc.wait(timeout=10)
    drive()
    before=target.read_bytes();drive(True);assert target.read_bytes()==before
    print('Native supplier receipt: actual file picker, explicit cancellation, one retained SHA-256, fresh reopen and byte exact export.',flush=True)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--app',type=Path,required=True);parser.add_argument('--checker',type=Path,required=True)
    parser.add_argument('--header',type=Path,required=True);parser.add_argument('--proof',type=Path,required=True)
    args=parser.parse_args();proof=args.proof.resolve();proof.mkdir(parents=True,exist_ok=False)
    with tempfile.TemporaryDirectory(prefix='ledger-supplier-ui-') as tmp:
        scenario(args.app.resolve(),args.header.resolve(),args.checker.resolve(),Path(tmp),proof)
