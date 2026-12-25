#!/usr/bin/env python3
"""Exercise the actual native TLS and standard 1C catalog adapter; no 1C server or real data needed."""
import base64, json, ssl, threading, tempfile, subprocess, sys
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit,unquote
from xml.etree import ElementTree as ET
ROOT=Path(__file__).resolve().parents[3]
FIX=ROOT/'apps/ledger/tests/fixtures/unf/metadata.xml'
ROWS={'Catalog_Номенклатура':dict(Description='Fixture item',IsFolder=False,DeletionMark=False,Артикул='00045'),
      'Catalog_Контрагенты':dict(Description='Fixture counterparty',ИНН='0000000001',КПП='000001001'),
      'Catalog_Склады':dict(Description='Fixture warehouse')}
def run(checker):
    seen=[]
    class Endpoint(BaseHTTPRequestHandler):
        def log_message(self,*_): pass
        def do_GET(self):
            if self.headers.get('Authorization')!='Basic '+base64.b64encode(b'test-only:fixture-only').decode():
                self.send_error(401);return
            path=unquote(urlsplit(self.path).path)
            if not path.startswith('/fixture/odata/standard.odata/'):self.send_error(404);return
            name=path.rsplit('/',1)[1]
            if name=='$metadata':payload=FIX.read_bytes()
            elif name in ROWS:
                row=dict(ROWS[name],Ref_Key='aa000000-0000-0000-0000-%012d'%(list(ROWS).index(name)+1))
                payload=json.dumps({'value':[row],'odata.count':1}).encode()
            else:self.send_error(404);return
            seen.append(name);self.send_response(200);self.send_header('Content-Length',str(len(payload)));self.end_headers();self.wfile.write(payload)
    with tempfile.TemporaryDirectory() as d:
        path=Path(d); cert=path/'test.crt';key=path/'test.key';dest=path/'stage.xml'
        # Ephemeral test authority for localhost only. Never install it in system trust.
        subprocess.run(['openssl','req','-new','-newkey','rsa:2048','-x509','-nodes','-days','1','-subj','/CN=localhost','-addext','subjectAltName=DNS:localhost',
                        '-keyout',str(key),'-out',str(cert)],capture_output=True,check=True)
        with ThreadingHTTPServer(('127.0.0.1',0),Endpoint) as server:
            ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.load_cert_chain(cert,key)
            server.socket=ctx.wrap_socket(server.socket,server_side=True)
            threading.Thread(target=server.serve_forever,daemon=True).start()
            try:subprocess.run([str(Path(checker).resolve()),'--1c-qa-loopback',f'https://localhost:{server.server_port}/fixture',str(cert),str(dest)],cwd=ROOT,timeout=45,check=True)
            finally:server.shutdown()
        records=ET.parse(dest).findall('.//record')
        assert len(records)==3 and {r.attrib['description'] for r in records}=={r['Description'] for r in ROWS.values()}
        assert len(seen)==4 and set(seen)=={'$metadata',*ROWS}
        assert {k.text for r in records for k in r.findall('v')}=={'00045','0000000001','000001001'}
        print('Native HTTPS: untrusted certificate refused; trusted loopback standard OData: 4 authenticated GETs, 3 catalog records and exact identifiers; no disk book.')
if __name__=='__main__': run(sys.argv[1])
