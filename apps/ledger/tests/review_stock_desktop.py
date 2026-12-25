"""Exercise the actual operator stock workspace, exclusively on a synthetic disposable local book."""
import argparse, os, subprocess, sys, tempfile, time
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
<items><item id="1" name="Blue cartridge" kind="goods" sku="INK-B" unit_id="1" vat_rate_id="1"/></items>
<documents><document id="1" date="2026-03-03" supply_date="2026-03-03" tax_date="2026-03-03" doc_type_id="1" warehouse_id="1" counterparty_id="1" number="SYN-1" amount="100" vat="22" total="122" exact_money="1" amount_minor="10000" vat_minor="2200" total_minor="12200" supply_kind="goods" tax_scheme="ordinary"/></documents>
<doc_lines><doc_line id="1" document_id="1" item_id="1" quantity="10" price="10" amount="100" vat="22" total="122" quantity_milli="10000" price_minor="1000" amount_minor="10000" vat_minor="2200" total_minor="12200" vat_rate_id="1"/></doc_lines></ib>''')
    controls=ids(header)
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
                    old=val(k);button(k);key(152)
                    for _ in old:key(127)
                    command('type '+value);time.sleep(.12)
                    assert val(k)==value,(k,val(k),value)
                window('Home')
                if stage==-1:
                    key(49,mods);window('Document Journal');row('ID_JOURNAL_PAGE_DOCUMENTS','Document Journal')
                    key(129);time.sleep(.12);key(143);time.sleep(.25);command('stop');proc.wait(timeout=8)
                    result=ET.parse(target).getroot()
                    assert result.find('documents')[0].get('posted')=='1' and len(result.find('entries'))>0,('actual purchase was not posted',result.find('documents')[0].attrib,(d/'app.log').read_text()[-600:])
                    return stage,'posted and saved the ordinary financial purchase'
                key(51,mods);window('Items')
                row('ID_ITEMS_PAGE_ITEMS','Items');row('ID_ITEMS_PAGE_WAREHOUSES','Items')
                key(73,mods|1);window('Warehouse Stock')
                assert 'Blue cartridge' in val('ITEM') and 'North stockroom' in val('LOCATION')
                assert val('UNIT').strip()!='Base unit:'
                expected='On hand: 10     Reserved: %s     Available: %s'%((0,10) if stage in (0,1,3,7) else ('1.75','8.25') if stage==6 else ('2.5','7.5'))
                assert val('BALANCE')==expected,(expected,val('BALANCE'))
                # Compare is strictly observational. Read the actual saved book
                # around native UI actions, not our expected operation count alone.
                before_count=target.read_bytes()
                if stage==2:
                    enter('OBSERVED','2');button('COMPARE')
                    assert val('COUNT_RESULT')=='Counted: 2. Difference from on hand: -8.',val('COUNT_RESULT')
                    assert val('COUNT_SHORTFALL')=='Reserved quantity not covered by this count: 0.5. Not saved.',val('COUNT_SHORTFALL')
                    if evidence:take_shot(p,evidence/'stocktake-reserved-shortfall.png')
                elif stage==0:
                    button('COMPARE');assert 'nonnegative count' in val('COUNT_RESULT')
                    enter('OBSERVED','0');button('COMPARE');assert 'Counted: 0. Difference from on hand: -10.' in val('COUNT_RESULT')
                    enter('OBSERVED','11.125');button('COMPARE');assert 'Difference from on hand: 1.125.' in val('COUNT_RESULT')
                assert target.read_bytes()==before_count,'comparison changed the financial book'
                enter('REFERENCE','PO-204/2')
                if stage==0:
                    enter('QUANTITY','20');button('RESERVE');assert 'Insufficient' in val('REVIEW')
                    enter('QUANTITY','2.5');button('RESERVE');assert 'Reserve 2.5' in val('REVIEW'),(val('REVIEW'),val('QUANTITY'),val('REFERENCE'),val('BALANCE'))
                    enter('QUANTITY','3');assert not val('REVIEW').strip()
                    button('CLOSE');assert not operations()
                elif stage==1:
                    enter('QUANTITY','2.5');button('RESERVE');assert 'Reserve 2.5' in val('REVIEW'),(val('REVIEW'),val('QUANTITY'),val('REFERENCE'),val('BALANCE'))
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
                elif stage==3:
                    button('RELEASE');assert 'No outstanding' in val('REVIEW');assert len(operations())==2
                    enter('REFERENCE','PO-205/1');enter('QUANTITY','2.5');button('RESERVE');button('CONFIRM')
                    assert val('BALANCE')=='On hand: 10     Reserved: 2.5     Available: 7.5'
                elif stage in (4,5,6):
                    enter('REFERENCE','PO-205/1');enter('QUANTITY','0.75');button('PARTIAL')
                    assert 'amendment reference' in val('REVIEW')
                    enter('AMENDMENT','ORDER-205-REV2');before=target.read_bytes();button('PARTIAL')
                    if stage in (4,5):
                        assert val('REVIEW')=='Release 0.75 of 2.5? 1.75 will remain reserved.',val('REVIEW')
                        if evidence and stage==4:take_shot(p,evidence/'partial-release-review.png')
                        if stage==4:
                            enter('QUANTITY','2.5');assert not val('REVIEW').strip()
                            button('PARTIAL');assert 'Full cancellation is a separate action' in val('REVIEW')
                            button('CLOSE');assert target.read_bytes()==before
                            return stage,'cancelled a reviewed amendment without a stock change'
                        button('CONFIRM');assert 'Saved to this book' in val('REVIEW')
                        assert val('BALANCE')=='On hand: 10     Reserved: 1.75     Available: 8.25'
                        changes=operations()
                        assert len(changes)==4 and changes[-1]['quantity_milli']=='750'
                        assert changes[-1]['original_id']==changes[-2]['id'] and changes[-1]['source_key'].startswith('amend/1 operator:')
                    else:
                        assert 'Amendment already saved. Still reserved: 1.75.' in val('REVIEW')
                        enter('QUANTITY','1');button('PARTIAL');assert 'already released a different quantity' in val('REVIEW')
                        assert target.read_bytes()==before
                        button('RELEASE');assert 'Release 1.75' in val('REVIEW')
                        button('CONFIRM');assert 'Saved to this book' in val('REVIEW')
                        assert len(operations())==5 and operations()[-1]['quantity_milli']=='1750'
                else:
                    enter('REFERENCE','PO-205/1');button('RELEASE');assert 'No outstanding' in val('REVIEW');assert len(operations())==5
                    enter('AMENDMENT','ORDER-205-REV2');enter('QUANTITY','0.75');button('PARTIAL')
                    assert 'Amendment already saved. Still reserved: 0.' in val('REVIEW')
                return stage,val('BALANCE') if stage else 'cancelled without stock movement'
            finally:
                if proc.poll() is None:proc.terminate();proc.wait(timeout=4)
    for stage in range(-1,8): print('Native operator stock stage',*native(stage),sep=' | ')

if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--app',type=Path,required=True);a.add_argument('--header',type=Path,required=True);a.add_argument('--evidence-dir',type=Path);args=a.parse_args()
    evidence=args.evidence_dir.resolve() if args.evidence_dir else None
    if evidence:evidence.mkdir(parents=False,exist_ok=False,mode=0o700)
    with tempfile.TemporaryDirectory(prefix='ledger-stock-review-') as tmp:scenario(args.app.resolve(),args.header.resolve(),Path(tmp),evidence)
