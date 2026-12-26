"""Independent, synthetic-only normalized v5 supplier archive qualification."""
import argparse,base64,copy,hashlib,sys,json,subprocess,tempfile,os
from pathlib import Path
import xml.etree.ElementTree as ET
ROOT=Path(__file__).resolve().parents[3]
from appwrite_normalized_test import FakeREST,ACCOUNT
from store import Store,Conflict,canonical,digest
from rest import Tables
from registry import Registry
from schema import parse_native,validate_root,schema_for


def run(source, export, original):
    original_bytes=original.read_bytes()
    raw=source.read_bytes()
    snapshot=parse_native(raw)
    assert snapshot['root']['orion-version']=='11'
    # This is independently generated test-owned evidence, never runtime migration.
    # Fresh reviewed v11 fixture has the exact current root and every native table.
    snapshot['root']={'orion-version':'11'}
    for t in schema_for(11):snapshot['tables'].setdefault(t,[])
    assert len(snapshot['tables']['supplier_originals'])==1
    def check_archive(s):
        tables=s['tables']
        original=tables['supplier_originals'][0]
        doc=next(d for d in tables['documents'] if d['id']==original['document_id'])
        rev=next(r for r in tables['posting_revisions'] if r['id']==original['posting_revision_id'])
        party=next(r for r in tables['counterparties'] if r['id']==original['counterparty_id'])
        assert doc['doc_type_id']==16 and doc['posted'] and doc['exact_money']
        assert doc['id']==rev['document_id']==original['document_id']
        assert rev['action']=='post' and rev['lines_captured'] and rev['exact_money']
        for k in ('doc_type_id','amount_minor','vat_minor','total_minor','number','date'):
            assert doc[k]==rev[k]
        assert doc['counterparty_id']==party['id']==original['counterparty_id']
        chunks=sorted(tables['supplier_original_chunks'],key=lambda x:x['ordinal'])
        assert [c['ordinal'] for c in chunks]==list(range(len(chunks)))
        assert all(c['original_id']==original['id'] for c in chunks)
        assert len({c['id'] for c in chunks})==len(chunks)
        parts=[base64.b64decode(c['data'],validate=True) for c in chunks]
        assert all(len(p)==1533 for p in parts[:-1])
        payload=b''.join(parts)
        assert len(payload)==original['size']==len(original_bytes)
        assert hashlib.sha256(payload).hexdigest()==original['sha256']
        assert payload==original_bytes
        return original,party,payload

    orig,party,payload=check_archive(snapshot)
    rest=FakeREST()
    def new():
        db=Tables(rest,'ledger-normalized-test')
        return Store(db,Registry(db),approved_seeds={digest(snapshot)})
    initial=new()
    # An altered archive specimen has no approved digest and must fail without writes.
    mutated=copy.deepcopy(snapshot);mutated['tables']['supplier_originals'][0]['source_number']='FORGED'
    try: initial.seed(ACCOUNT,'de-2026:unapproved','forged',mutated)
    except ValueError: pass
    else: raise AssertionError('unapproved history admitted')
    assert not rest.rows and not rest.txs
    seed=initial.seed(ACCOUNT,'de-2026:v11-reviewed-archive','initial',snapshot)
    assert seed['r']==1
    book=seed['b']
    def plain(opened):
        assert set(opened['tables'])==set(snapshot['tables'])
        for t,rows in opened['tables'].items():
            assert [x['o'] for x in rows]==[(i+1)*1024 for i in range(len(rows))]
        return {'root':opened['root'],'tables':{t:[x['v'] for x in rows] for t,rows in opened['tables'].items()}}
    opened=new().open(ACCOUNT,'de-2026:v11-reviewed-archive')
    assert canonical(plain(opened))==canonical(snapshot)
    check_archive(plain(opened))
    # No unsupported archive write may stage any transaction or mutate persisted rows.
    patches=[
     [['supplier_originals',orig['id'],'u',{'source_number':'forged'}]],
     [['supplier_originals',orig['id'],'d',{}]],
     [['supplier_originals',999,'c',{'ord':999999,'source_number':'new'}]],
     [['supplier_original_chunks',snapshot['tables']['supplier_original_chunks'][0]['id'],'u',{'data':'QQ=='}]],
     [['supplier_original_chunks',999,'c',{'ord':999999,'original_id':orig['id'],'ordinal':999,'data':'QQ=='}]],
     [['supplier_original_chunks',snapshot['tables']['supplier_original_chunks'][0]['id'],'d',{}]],
     [['posting_revisions',orig['posting_revision_id'],'u',{'number':'altered'}]],
     [['documents',orig['document_id'],'u',{'total_minor':999}]],
    ]
    for i,p in enumerate(patches):
        before=copy.deepcopy(rest.rows);n=len(rest.requests)
        try: new().save(ACCOUNT,book,1,'bad'+str(i),p)
        except (ValueError,Conflict): pass
        else: raise AssertionError('bad archive edit admitted '+str(i))
        assert rest.rows==before
        assert all(m=='GET' for m,_,_ in rest.requests[n:]),rest.requests[n:]
    for t in ('supplier_originals','supplier_original_chunks'):
        n=len(rest.requests)
        try: new().save(ACCOUNT,book,1,'omit-'+t,[],q=[[t,False]])
        except (ValueError,TypeError): pass
        else: raise AssertionError('nonempty archive omission admitted')
        assert all(m=='GET' for m,_,_ in rest.requests[n:])
    assert new().open(ACCOUNT,'de-2026:v11-reviewed-archive')['r']==1
    # One permitted master-name edit, archive snapshot remains totally untouched.
    renamed='Synthetic renamed supplier after capture'
    assert new().save(ACCOUNT,book,1,'rename',[['counterparties',party['id'],'u',{'name':renamed}]])['r']==2
    reopened=plain(new().open(ACCOUNT,'de-2026:v11-reviewed-archive'))
    expect=copy.deepcopy(snapshot)
    next(r for r in expect['tables']['counterparties'] if r['id']==party['id'])['name']=renamed
    assert canonical(reopened)==canonical(expect)
    _,new_party,new_payload=check_archive(reopened)
    assert new_party['name']==renamed and new_payload==original_bytes
    # Serialize entirely through independent XML encoder retaining source table/field presence,
    # then read it back through exact published v5 schema. Native C read-only verifier consumes file.
    sch=schema_for(11)
    xml=ET.Element('ib',reopened['root'])
    for t,rows in reopened['tables'].items():
        tab=ET.SubElement(xml,t)
        for row in rows:
            attrs={}
            for k,v in row.items():
                kind=sch[t][k]['type']
                attrs[k]=('1' if v else '0') if kind=='boolean' else format(v,'.17g') if kind=='double' else str(v)
            ET.SubElement(tab,'row',attrs)
    ET.ElementTree(xml).write(export,encoding='utf-8',xml_declaration=True)
    roundtrip=parse_native(export.read_bytes())
    assert canonical(roundtrip)==canonical(reopened)
    assert check_archive(roundtrip)[2]==original_bytes
    # Distinct synthetic type-boundary fixture, never altering genuine archive or approved history.
    # Positive/negative values >2^53 in otherwise empty profile-bound test book.
    precision={'root':{'orion-version':'11'},'tables':{t:[] for t in schema_for(11)}}
    precision['tables']['organizations']=[{'id':1,'name':'Synthetic precision fixture','country_code':'DE'}]
    precision['tables']['entries']=[{'id':1,'amount_minor':9007199254740993},{'id':2,'amount_minor':-9223372036854775808},{'id':3,'amount_minor':9223372036854775807}]
    db=Tables(rest,'ledger-normalized-test')
    prec=Store(db,Registry(db),approved_seeds={digest(precision)})
    prec.seed(ACCOUNT,'de-2026:int64-synthetic','prec',precision)
    actual=prec.open(ACCOUNT,'de-2026:int64-synthetic')
    assert canonical([x['v'] for x in actual['tables']['entries']])==canonical(precision['tables']['entries'])
    print('exact native v11 typed fields, source SHA',orig['sha256'],'source bytes',len(payload),'row count',sum(map(len,snapshot['tables'].values())))
    print('opening and source relations',orig['id'],orig['document_id'],orig['posting_revision_id'],orig['counterparty_id'])
    print('10 gated update/create/delete/presence denials before staging; source survives master rename; int64 signed endpoints + >2^53 exact')
    print('reopened native XML SHA',hashlib.sha256(export.read_bytes()).hexdigest())

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--supplier-test",type=Path,required=True)
    args=parser.parse_args()
    binary=args.supplier_test.resolve()
    with tempfile.TemporaryDirectory(prefix="ledger-v5-supplier-archive-") as directory:
        work=Path(directory)
        # Native fixture writes only the private temporary build/ directory;
        # checked-in rules, fixture source and resources are read via symlinks.
        for name in ("apps","share"):
            (work/name).symlink_to(ROOT/name,target_is_directory=True)
        env={**os.environ,"EGL_PLATFORM":"surfaceless"}
        subprocess.run([str(binary)],cwd=work,env=env,check=True,timeout=60)
        fixtures=list((work/"build").glob("ledger-fixture-*"))
        assert len(fixtures)==1,fixtures
        fixture=fixtures[0]
        xml=work/"reopened-v11.xml"
        original=fixture/"supplier-source.xml"
        run(fixture/"infobase.xml",xml,original)
        output=work/"native-export.xml"
        subprocess.run([str(binary),"--verify-v5-archive",str(xml),str(output)],
                       cwd=work,env=env,check=True,timeout=30)
        assert output.read_bytes()==original.read_bytes()
        print("Independent native v11 source re-export:",len(output.read_bytes()),hashlib.sha256(output.read_bytes()).hexdigest())

if __name__=="__main__":
    main()
