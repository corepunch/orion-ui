"""Reopen the same disposable order in new and optional pre-amendment native executables."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[3]
KEY = 'amend/1 market:order-41/rev-2/line-a'

def verify(stock_test, runner, previous=None):
    with tempfile.TemporaryDirectory(prefix='ledger-partial-release-') as tmp:
        base=Path(tmp); seed=base/'seed'; seed.mkdir()
        subprocess.run([stock_test],cwd=ROOT,env={**os.environ,'ORION_STOCK_AMEND_FIXTURE':str(seed/'infobase.xml')},
                       check=True,stdout=subprocess.DEVNULL)
        record=ET.parse(seed/'infobase.xml').getroot()
        def find(tab, field, value):
            matches=[r for r in record.find(tab) if r.get(field)==value]
            assert len(matches)==1
            return int(matches[0].get('id'))
        hold=find('stock_operations','source_key','marketplace/approved-order-41/line-a')
        receipt=find('stock_operations','source_key',KEY)
        item=find('items','sku','QA-AMEND'); location=find('warehouses','name','Synthetic amendment location')
        def run(binary,label,lua,delta=0):
            book=base/label; shutil.copytree(seed,book)
            script=base/(label+'.lua'); script.write_text(f"""local h={hold}; local k="{KEY}"
local function balance(held)
  local b=ledger.stock_balance({item},{location}); assert(b.on_hand_milli==6750 and b.reserved_milli==held and b.available_milli==6750-held)
end
balance(6750)
{lua}
""")
            subprocess.run([binary,'--config','ru-2026','--share',str(ROOT/'apps/ledger/share'),'--data',str(book),
                            '--script',str(script),'--write'],check=True,cwd=ROOT)
            saved=ET.parse(book/'infobase.xml').getroot()
            assert record.get('orion-version')==saved.get('orion-version')=='8'
            # Compare accounting and inventory rows, not optional formatting.
            for table in record:
                old=[r.attrib for r in table]; new=[r.attrib for r in saved.find(table.tag)]
                if table.tag=='stock_operations' and delta:
                    assert new[:-1]==old and len(new)==len(old)+1
                    assert new[-1]['quantity_milli']=='2500' and int(new[-1]['original_id'])==hold
                else: assert new==old,table.tag
        run(runner,'current',f"""
assert(type(ledger.stock_release_quantity)=='function')
ledger.transaction(function()
  assert(ledger.stock_release_quantity(k,h,5500,1750)=={receipt})
  assert(not pcall(ledger.stock_release_quantity,k,h,4500,1750))
  assert(not pcall(ledger.stock_release_quantity,k,h,5500,1500))
  assert(not pcall(ledger.stock_release_quantity,'amend/1 new:stale',h,5500,1250))
  assert(not pcall(ledger.stock_release,k,h,1750))
end)
balance(6750)
""")
        if previous:
            run(previous,'older-refuse',"""
assert(ledger.stock_release_quantity==nil)
ledger.transaction(function()
  assert(not pcall(function() ledger.stock_release_quantity(k,h,5500,1750) end))
  -- The old binding ignored extra positional arguments! The new tagged key
  -- still rejects this mistaken fallback, including on an unmodified old binary.
  assert(not pcall(ledger.stock_release,k,h,1750))
end)
balance(6750)
""")
            run(previous,'older-full',"""
ledger.transaction(function() assert(ledger.stock_release('marketplace/approved-order-41/cancel-rest-v1',h)>0) end)
balance(4250)
""",delta=1)
        print('Native amendment replay and invariant tables verified; old binary tested:', bool(previous))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('stock-test','runner','previous'):
        p.add_argument('--'+name,type=lambda s:Path(s).resolve(),required=name!='previous')
    a=p.parse_args();verify(a.stock_test,a.runner,a.previous)
