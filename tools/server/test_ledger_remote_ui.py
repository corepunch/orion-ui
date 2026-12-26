"""Actual native form plus loopback server and disposable synthetic infobases."""
import argparse, hashlib, importlib.util, os, pathlib, subprocess, tempfile, threading, sys
import xml.etree.ElementTree as ET
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parent))
from country_service_fixture import FIXTURES, seed
root=pathlib.Path(__file__).resolve().parents[2]
spec=importlib.util.spec_from_file_location('server',root/'tools/orion_server.py')
server=importlib.util.module_from_spec(spec);spec.loader.exec_module(server)

def run(country):
    with tempfile.TemporaryDirectory() as temp:
        p=pathlib.Path(temp);state=p/'company';profile=p/'profile';profile.mkdir(mode=0o700)
        source=None
        if country in FIXTURES:
            source=p/'seed';source.mkdir()
            seed(root/'apps/ledger/share',country,source/'infobase.xml')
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
                    assert d.get('comment')=='QA reviewed original' and d.get('supply_kind')==FIXTURES[country]['kind']
                    assert d.get('total_minor')==str(FIXTURES[country]['net']+FIXTURES[country]['vat']) and d.get('posted','0')=='0'
                    assert not any(e.get('document_id')=='3' for e in t.findall('entries/entry'))
            finally:http.shutdown();thread.join();company.close()
for country in ([os.environ['ORION_TEST_COUNTRY']] if 'ORION_TEST_COUNTRY' in os.environ else ['DE','RU',*FIXTURES]):
    assert country in ('RU','DE',*FIXTURES)
    run(country)
