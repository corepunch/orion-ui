"""Network-free persistence invariants, schema coverage and conflict cases."""
import sys,hashlib,tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
ROOT=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(ROOT/"share"),str(ROOT/"appwrite")]
import reference_client as cloud
import provision
import seed_examples
class Fake:
    def __init__(self): self.namespace="a"*64; self.rows={}; self.fail=None; self.drop=False
    def create(self,t,k,data,permissions):
        if self.fail==t: raise cloud.Failure("unavailable")
        if (t,k) in self.rows: raise cloud.ApiFailure(409,"row_already_exists")
        self.rows[t,k]={**data,"$id":k,"$permissions":permissions}
        if self.drop and t==cloud.META:
            self.drop=False; raise cloud.Failure("lost reply")
    def find(self,t,qs):
        rows=[r for (table,_),r in self.rows.items() if table==t]
        for q in qs:
            m=q["method"];v=q.get("values",[0])[0];a=q.get("attribute")
            if m=="equal":rows=[r for r in rows if r[a]==v]
            elif m in ("orderAsc","orderDesc"):rows.sort(key=lambda r:r[a],reverse=m=="orderDesc")
            elif m=="cursorAfter":rows=rows[next(i+1 for i,r in enumerate(rows) if r["$id"]==v):]
            elif m=="limit":limit=v
        return rows[:limit]
class Tests(unittest.TestCase):
    def setUp(self):
        self.api=Fake(); self.schema=cloud.model(); self.book=self.open()
    def test_public_example_seed_uses_release_allowlist_and_cloud_flag(self):
        with tempfile.TemporaryDirectory() as temporary:
            config_root=Path(temporary)/"share/configurations"
            config_root.mkdir(parents=True)
            path=config_root/"index.xml"
            path.write_text('''<catalog><configurations>
              <configuration id="3" code="ru-2026" cloud_example="1"/>
              <configuration id="4" code="de-2026" cloud_example="1"/>
              <configuration id="5" code="gb-2026"/>
            </configurations><languages/></catalog>''',encoding="utf-8")
            with patch.object(seed_examples,"ROOT",Path(temporary)):
                self.assertEqual(seed_examples.current_examples(),["de-2026"])
                path.write_text('''<catalog><configurations>
                  <configuration id="3" code="ru-2026" cloud_example="1"/>
                  <configuration id="9" code="future-2028" cloud_example="1"/>
                </configurations><languages/></catalog>''',encoding="utf-8")
                with self.assertRaises(ValueError):
                    seed_examples.current_examples()
    def open(self):
        b=cloud.Books(self.api,"qa","ru-2003","my book");b.load();return b
    def xml(self,org="Q",with_lock=False):
        data={"organizations":[{"id":1,"name":org}],"entries":[{"id":i+1,"amount_minor":9007199254740993+i} for i in range(104)]}
        if with_lock: data.update({"period_locks":[{"id":1}],"posting_revisions":[{"id":2}]})
        return cloud.as_xml({"orion-version":"8"},data)
    def test_private_namespace_and_simultaneous_open(self):
        same=self.open()
        self.assertEqual(self.book.rev_id(1),same.rev_id(1))
        other=Fake();other.namespace="b"*64
        different=cloud.Books(other,"qa","ru-2003","my book")
        self.assertNotEqual(different.rev_id(1),self.book.rev_id(1))
        self.book.save(self.xml())
        self.assertRaises(cloud.Failure,same.save,self.xml("different"))
    def test_schema(self):
        self.assertEqual(self.schema,{t:{k:f["type"] for k,f in fs.items()} for t,fs in provision.native_types().items()})
        self.assertEqual(len(self.schema),35)
    def test_local_bank_evidence_is_outside_the_cloud_contract(self):
        for version,tables in (
            ("9", {"organizations":[{"id":1}]}),
            ("8", {"documents":[{"id":1,"bank_transaction":"SYNTHETIC"}]}),
            ("8", {"bank_allocations":[{"id":1}]}),
        ):
            with self.subTest(version=version, tables=tables):
                xml=cloud.as_xml({"orion-version":version},tables)
                self.assertRaises(cloud.Failure,self.book.save,xml)
        self.assertFalse(self.api.rows)
    def test_synthetic_reference_projection_refuses_nonempty_local_evidence(self):
        empty = cloud.as_xml({"orion-version":"9", "orion-history":"8,9"},
                             {"organizations":[{"id":1}], "bank_allocations":[]})
        projected = provision.synthetic_fixture_v8(empty)
        self.assertEqual(cloud.parse_xml(projected,self.schema)[0],
                         {"orion-version":"8", "orion-history":"8"})
        nonempty = cloud.as_xml({"orion-version":"9"},{"documents":[{"id":1,"bank_transaction":"0"}]})
        self.assertRaises(ValueError,provision.synthetic_fixture_v8,nonempty)
    def test_generation_three_preserves_legacy_and_archive_bytes(self):
        self.book.save(self.xml())
        legacy=self.open()
        model2=provision.native_types(2);model3=provision.native_types(3)
        self.assertEqual(set(model3)-set(model2),{"issued_originals","issued_original_chunks"})
        self.assertTrue(all(model3[t]==v for t,v in model2.items()))
        self.assertEqual(cloud.model(3),{t:{k:f["type"] for k,f in fs.items()} for t,fs in model3.items()})
        archive=cloud.Books(self.api,"qa","ru-2003","my book",allow_issued=True);archive.load()
        ordinary=archive.head();archive.save(self.xml());self.assertEqual(archive.head(),ordinary)
        meta,tables=cloud.parse_xml(self.xml(),cloud.model());meta["orion-version"]="10"
        meta["orion-history"]="8,9,10"
        def original(i,number,day,payload):
            return {"id":i,"document_id":i,"posting_revision_id":i,"form_id":1,"size":4,
                "sha256":hashlib.sha256(payload).hexdigest(),"template_sha256":hashlib.sha256(b"template").hexdigest(),
                "document_number":number,"document_date":day,"filename":number+".html","configuration":"ru-2026","issued_utc":day+"T12:00:00Z"}
        tables["documents"]=[{"id":1,"number":"QA-1","date":"2026-03-10","posted":True,"exact_money":True,"doc_type_id":1,"amount_minor":400,"vat_minor":76,"total_minor":476}]
        tables["posting_revisions"]=[{"id":1,"document_id":1,"number":"QA-1","date":"2026-03-10","action":"post","exact_money":True,"lines_captured":True,"doc_type_id":1,"amount_minor":400,"vat_minor":76,"total_minor":476}]
        tables["issued_originals"]=[original(1,"QA-1","2026-03-10",b"ABCD")]
        tables["issued_original_chunks"]=[{"id":1,"original_id":1,"ordinal":0,"data":"QUJDRA=="}]
        data=cloud.as_xml(meta,tables);archive.save(data)
        after=len(self.api.rows)
        self.assertRaises(cloud.Failure,legacy.save,self.xml("must not publish"))
        self.assertRaises(cloud.Failure,self.open)
        self.assertRaises(cloud.Failure,archive.save,self.xml())
        tables["issued_original_chunks"][0]["data"]="bad";self.assertRaises(cloud.Failure,archive.save,cloud.as_xml(meta,tables))
        self.assertEqual(len(self.api.rows),after)
        tables["issued_original_chunks"][0]["data"]="QUJDRA=="
        tables["documents"][0]["bank_transaction"]="LOCAL-BANK"
        self.assertRaises(cloud.Failure,archive.save,cloud.as_xml(meta,tables))
        del tables["documents"][0]["bank_transaction"]
        tables["revision_bank_allocations"]=[{"id":1}]
        self.assertRaises(cloud.Failure,archive.save,cloud.as_xml(meta,tables))
        del tables["revision_bank_allocations"]
        self.assertEqual(len(self.api.rows),after)
        tables["documents"][0]["amount_minor"]=401
        self.assertRaises(cloud.Failure,archive.save,cloud.as_xml(meta,tables));self.assertEqual(len(self.api.rows),after)
        tables["documents"][0]["amount_minor"]=400;tables["posting_revisions"][0]["doc_type_id"]=2
        self.assertRaises(cloud.Failure,archive.save,cloud.as_xml(meta,tables));self.assertEqual(len(self.api.rows),after)
        tables["posting_revisions"][0]["doc_type_id"]=1;tables["organizations"][0]["name"]="New masters"
        archive.save(cloud.as_xml(meta,tables))
        recovery=cloud.Books(self.api,"qa","ru-2003","my book",allow_issued=True)
        self.assertEqual(cloud.parse_xml(recovery.load(),cloud.model(3)),(meta,tables))
        old_archives=sum(t.startswith("issued_original") for t,k in self.api.rows)
        tables["documents"].append({"id":2,"number":"QA-2","date":"2026-03-11","posted":True,"exact_money":True,"doc_type_id":1,"amount_minor":400,"vat_minor":76,"total_minor":476})
        tables["posting_revisions"].append({"id":2,"document_id":2,"number":"QA-2","date":"2026-03-11","action":"post","exact_money":True,"lines_captured":True,"doc_type_id":1,"amount_minor":400,"vat_minor":76,"total_minor":476})
        tables["issued_originals"].append(original(2,"QA-2","2026-03-11",b"EFGH"))
        tables["issued_original_chunks"].append({"id":2,"original_id":2,"ordinal":0,"data":"RUZHSA=="})
        recovery.save(cloud.as_xml(meta,tables))
        self.assertEqual(sum(t.startswith("issued_original") for t,k in self.api.rows),old_archives+2)
        final=cloud.Books(self.api,"qa","ru-2003","my book",allow_issued=True)
        self.assertEqual(cloud.parse_xml(final.load(),cloud.model(3)),(meta,tables))
    def test_atomic_all_and_conflicts(self):
        old=self.open();self.book.save(self.xml(with_lock=True));reopened=self.open()
        self.assertEqual(cloud.parse_xml(reopened.load(),self.schema),cloud.parse_xml(self.xml(with_lock=True),self.schema))
        self.assertRaises(cloud.Failure,old.save,self.xml("unwanted"))
        committed=self.book.man.copy();self.api.fail=cloud.META
        self.assertRaises(cloud.Failure,self.book.save,self.xml("changed"))
        self.assertEqual(self.open().man,committed)
        self.api.fail=None;self.book.save(self.xml("changed"))
        self.assertEqual(self.book.rev,2)
        self.assertEqual(self.book.man["tables"]["entries"],committed["tables"]["entries"])
    def test_lost_reply_does_not_duplicate_a_save(self):
        self.api.drop=True
        self.assertRaises(cloud.Failure,self.book.save,self.xml())
        self.book.save(self.xml())
        self.assertEqual(self.book.rev,1)
    def test_changed_draft_after_lost_reply_requires_reload(self):
        self.api.drop=True; self.assertRaises(cloud.Failure,self.book.save,self.xml())
        self.assertRaises(cloud.Failure,self.book.save,self.xml("different"))
        self.assertEqual(self.open().rev,1)
    def test_corruption_rejected(self):
        self.book.save(self.xml())
        target=next(r for (t,_),r in self.api.rows.items() if t=="organizations");target["name"]="changed"
        self.assertRaises(cloud.Failure,self.open)
if __name__=="__main__":unittest.main()
