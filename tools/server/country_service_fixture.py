"""Synthetic, never live tax registration or source-delivery evidence."""
from pathlib import Path
import xml.etree.ElementTree as ET

FIXTURES = {
    'GB': dict(kind='gb_once_sent', reference='QA dispatch 230', supply='2027-03-20', issue='2027-04-04', item=1, vatid=1, quantity='1.000', price='100.00', net=10000, vat=2000),
    'IE': dict(kind='ie_table_meal', reference='QA table service 17', supply='2027-01-01', issue='2027-01-01', item=3, vatid=3, quantity='2.000', price='24.99', net=4998, vat=450),
    'NZ': dict(kind='nz_b2b_tsi', reference='QA GST registration disclosed', supply='2027-01-01', issue='2027-01-01', item=1, vatid=1, quantity='1.000', price='100.00', net=10000, vat=1500),
    'MT': dict(kind='mt_it_support', reference='QA reviewed Article 10 on-site support', supply='2027-01-01', issue='2027-01-01', item=1, vatid=1, quantity='1.000', price='100.00', net=10000, vat=1800),
}


def seed(share: Path, country: str, target: Path):
    tree=ET.parse(share/'configurations'/f'{country.lower()}-2026'/'demo.xml')
    root=tree.getroot()
    customer=root.find('counterparties/counterparty')
    if country in ('GB','IE'):
        customer.set('vat_id','GB999999982' if country=='GB' else 'IE9999998Y')
    if country=='IE':
        ET.SubElement(root.find('items'),'item',id='3',sku='QA-MEAL',name='Prepared hot meal served at restaurant table',kind='service',unit_id='2',vat_rate_id='0',price='0')
    if country in ('NZ','MT'):
        org=root.find('organizations/organization')
        customer.set('vat_id','888-888-888' if country=='NZ' else 'MT88888888')
        root.find('items/item').set('kind','service')
        if country=='MT':
            org.set('vat_verified_on','2026-10-01')
            org.set('vat_verification_reference','QA synthetic evidence, never actual registration')
            root.find('items/item').set('name','On-site software support by the hour')
        ET.SubElement(root.find('items'),'item',id='3',sku='QA-NOT-SERVICE',name='Not a reviewed service',kind='goods',unit_id='1',vat_rate_id='1',price='0')
        for (i,name,changes) in [
          (3,'No GST/VAT identity or contact',dict(address='',phone='',vat_id='',vat_verification_reference='')),
          (4,'Registered identity not disclosed',dict(registration_kind='none')),
          (5,'Foreign customer',dict(country_code='AU' if country=='NZ' else 'IT')),
          (6,'Same registration',dict(vat_id=org.get('vat_id'))),
          (7,'Future-dated registration record',dict(vat_verified_on='2027-01-02')),
          (8,'Phone only registered recipient',dict(address='',vat_id='',phone='+64 SYNTHETIC 000')),
        ]:
            data=dict(customer.attrib);data.update(changes);data.update(id=str(i),name='QA '+name)
            if i>=3 and i!=6 and data.get('vat_id'):
                data['vat_id']=f'887-000-00{i}' if country=='NZ' else f'MT8870000{i}'
            ET.SubElement(root.find('counterparties'),'counterparty',data)
    tree.write(target,encoding='utf-8',xml_declaration=True)
