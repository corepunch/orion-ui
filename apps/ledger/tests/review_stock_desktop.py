"""Exercise the actual operator stock workspace, exclusively on a synthetic disposable local book."""
import argparse, os, re, subprocess, sys, tempfile, time
from pathlib import Path
import xml.etree.ElementTree as ET
from review_1c_desktop import ids, port, rc, wait, take_shot

def scenario(app,header,d,evidence):
    home=d/'home'; book=d/'book'; home.mkdir();book.mkdir()
    target=book/'infobase.xml'
    target.write_text('''<ib orion-version="8">
<organizations><organization id="1" country_code="RU" name="Synthetic warehouse"/></organizations>
<counterparties><counterparty id="1" name="Synthetic supplier"/></counterparties>
<warehouses><warehouse id="1" name="North stockroom"/></warehouses>
<items><item id="1" name="Blue cartridge" sku="INK-B" unit_id="1" vat_rate_id="1"/></items>
<documents><document id="1" date="2026-03-03" supply_date="2026-03-03" tax_date="2026-03-03" doc_type_id="1" warehouse_id="1" counterparty_id="1" number="SYN-1" supply_kind="goods" tax_scheme="ordinary"/></documents>
<doc_lines><doc_line id="1" document_id="1" item_id="1" quantity="10" price="10" vat_rate_id="1"/></doc_lines></ib>''')
    controls=ids(header); stockcommand=2000+int(re.search(r'#define ID_CATALOG_STOCK \(ID_COMMAND_BASE \+ (\d+)\)',header.read_text())[1])
    env=dict(os.environ,HOME=str(home),CFFIXED_USER_HOME=str(home),XDG_CONFIG_HOME=str(home))
    p=port();mods=8 if sys.platform=='darwin' else 2
    def operations():
        records=ET.parse(target).find('stock_operations')
        return [r.attrib.copy() for r in records] if records is not None else []
    def native(stage):
        with (d/'app.log').open('ab') as log:
            proc=subprocess.Popen([str(app),'--offscreen','-rc',str(p),'--config','ru-2026','--lang','en','--data',str(book),'--no-assistant'],cwd=d,env=env,stdout=log,stderr=log)
            try:
                def window(title):return wait(proc,'list_windows',p,title)
                def command(s):return rc(p,s)
                def ctrl(k,t):command('click_ctrl %d %s'%(controls[k] if not isinstance(k,int) else k,t))
                def key(n,mod=0):command('key %d %d'%(n,mod))
                def row(k,t):
                    rect=command('get_ctrl_rect %d %s'%(controls[k],t)).splitlines()[0].split()[1:]
                    x,y,w,h=map(int,rect);command('click %d %d'%(x+60,y+32));time.sleep(.12)
                def val(k):return command('get_text %d Warehouse Stock'%controls['ID_WAREHOUSE_STOCK_'+k]).splitlines()[0].removeprefix('text ')
                def button(k):ctrl('ID_WAREHOUSE_STOCK_'+k,'Warehouse Stock');time.sleep(.1)
                def enter(k,value):
                    button(k);key(65,mods);command('type '+value);time.sleep(.1)
                window('Home')
                if stage==0:
                    key(49,mods);window('Document Journal');row('ID_JOURNAL_PAGE_DOCUMENTS','Document Journal')
                    key(143);time.sleep(.3);key(83,mods);time.sleep(.2)
                    assert len(ET.parse(target).find('entries'))>0,('actual purchase must be posted first',command('list_windows'),(d/'app.log').read_text()[-600:])
                key(51,mods);window('Items')
                row('ID_ITEMS_PAGE_ITEMS','Items');row('ID_ITEMS_PAGE_WAREHOUSES','Items')
                ctrl(stockcommand,'Items');window('Warehouse Stock')
                assert 'Blue cartridge' in val('ITEM') and 'North stockroom' in val('LOCATION')
                assert val('UNIT').strip()!='Base unit:'
                expected='On hand: 10     Reserved: %s     Available: %s'%((0,10) if stage in (0,1,3) else ('2.5','7.5'))
                assert val('BALANCE')==expected,(expected,val('BALANCE'))
                enter('REFERENCE','PO-204/2')
                if stage==0:
                    enter('QUANTITY','20');button('RESERVE');assert 'Insufficient' in val('REVIEW')
                    enter('QUANTITY','2.5');button('RESERVE');assert 'Reserve 2.5' in val('REVIEW')
                    enter('QUANTITY','3');assert not val('REVIEW').strip()
                    button('CLOSE');assert not operations()
                elif stage==1:
                    enter('QUANTITY','2.5');button('RESERVE');assert 'Reserve 2.5' in val('REVIEW')
                    if evidence:take_shot(p,evidence/'reserve-review.png')
                    button('CONFIRM');assert 'Saved to this book' in val('REVIEW')
                    assert val('BALANCE')=='On hand: 10     Reserved: 2.5     Available: 7.5',val('BALANCE')
                    assert len(operations())==1 and operations()[0]['quantity_milli']=='2500'
                elif stage==2:
                    enter('QUANTITY','2.5');button('RESERVE');assert 'Already recorded' in val('REVIEW')
                    enter('QUANTITY','3');button('RESERVE');assert 'different quantity' in val('REVIEW')
                    button('RELEASE');assert 'Release 2.5' in val('REVIEW')
                    if evidence:take_shot(p,evidence/'release-review.png')
                    button('CONFIRM');assert 'Saved to this book' in val('REVIEW')
                    assert len(operations())==2 and operations()[1]['original_id']==operations()[0]['id']
                else:
                    button('RELEASE');assert 'No outstanding' in val('REVIEW');assert len(operations())==2
                return stage,val('BALANCE') if stage else 'cancelled without stock movement'
            finally:
                if proc.poll() is None:proc.terminate();proc.wait(timeout=4)
    for stage in range(4): print('Native operator stock stage',*native(stage),sep=' | ')

if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--app',type=Path,required=True);a.add_argument('--header',type=Path,required=True);a.add_argument('--evidence-dir',type=Path);args=a.parse_args()
    evidence=args.evidence_dir.resolve() if args.evidence_dir else None
    if evidence:evidence.mkdir(parents=False,exist_ok=False,mode=0o700)
    with tempfile.TemporaryDirectory(prefix='ledger-stock-review-') as tmp:scenario(args.app.resolve(),args.header.resolve(),Path(tmp),evidence)
