"""Network-free persistence invariants, schema coverage and conflict cases."""
import sys
import unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(ROOT/"share"),str(ROOT/"appwrite")]
import reference_client as cloud
import provision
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
