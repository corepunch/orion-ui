"""Actual native form plus loopback server and disposable synthetic infobases."""
import argparse, hashlib, importlib.util, os, pathlib, subprocess, tempfile, threading
import xml.etree.ElementTree as ET
root=pathlib.Path(__file__).resolve().parents[2]
spec=importlib.util.spec_from_file_location('server',root/'tools/orion_server.py')
server=importlib.util.module_from_spec(spec);spec.loader.exec_module(server)

def run(country):
    with tempfile.TemporaryDirectory() as temp:
        p=pathlib.Path(temp);state=p/'company';profile=p/'profile';profile.mkdir(mode=0o700)
        source=None
        if country in ('GB','IE'):
            source=p/'seed';source.mkdir()
            t=ET.parse(root/f'apps/ledger/share/configurations/{country.lower()}-2026/demo.xml')
            t.getroot().find('counterparties/counterparty').set('vat_id','GB999999982' if country=='GB' else 'IE9999998Y')
            if country=='IE':ET.SubElement(t.getroot().find('items'),'item',id='3',sku='QA-MEAL',name='Prepared table meal',kind='service',unit_id='2',vat_rate_id='0',price='0')
            t.write(source/'infobase.xml',encoding='utf-8',xml_declaration=True)
        server.initialize(argparse.Namespace(state=state,application='ledger',country=country,configuration=None,executable=root/'build/bin/ledger-run',resources=root/'apps/ledger/share',source=source))
        token='disposable-integration-test-token'
        (state/'users.json').unlink();server.private_write(state/'users.json',server.canonical([{'id':'tester','role':'admin','token_sha256':hashlib.sha256(token.encode()).hexdigest()}]))
        company=server.Company(state)
        with server.BusinessServer(('127.0.0.1',0),server.Handler) as http:
            http.company=company
            thread=threading.Thread(target=http.serve_forever,args=(.01,));thread.start()
            try:
                env=dict(os.environ,ORION_SERVER_URL=f'http://127.0.0.1:{http.server_port}',ORION_SERVER_TOKEN=token,ORION_REMOTE_PROFILE=str(profile),ORION_TEST_COUNTRY=country)
                subprocess.run([root/'build/bin/test_ledger_remote_ui_test'],cwd=root,env=env,timeout=140,check=True)
                if source:
                    cur=company.db.execute('SELECT snapshot FROM current').fetchone()[0]
                    t=ET.parse(state/'snapshots'/cur/'infobase.xml').getroot()
                    d=next(x for x in t.find('documents') if x.get('id')=='3')
                    assert d.get('comment')=='QA reviewed original' and d.get('supply_kind')==('gb_once_sent' if country=='GB' else 'ie_table_meal')
                    assert d.get('total_minor')==('12000' if country=='GB' else '5448') and d.get('posted','0')=='0'
                    assert not any(e.get('document_id')=='3' for e in t.findall('entries/entry'))
            finally:http.shutdown();thread.join();company.close()
for country in ([os.environ['ORION_TEST_COUNTRY']] if 'ORION_TEST_COUNTRY' in os.environ else ['DE','RU','GB','IE']):
    assert country in ('RU','DE','GB','IE')
    run(country)
