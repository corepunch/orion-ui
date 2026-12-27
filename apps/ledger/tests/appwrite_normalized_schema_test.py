"""Offline-only checks for fresh normalized storage metadata and native rows."""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import unittest
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"appwrite/normalized"))
import schema

class Contract(unittest.TestCase):
    def setUp(self):
        self.s = schema.load_schema()
    def test_isolated_r1_storage_plan(self):
        from provision_plan import HERE, plan
        registry=json.loads((HERE.parent/"identity/schema.json").read_text(encoding="utf-8"))
        args=("offline", "ledger-normalized-test", self.s, registry)
        r1=plan(*args,r1=True)
        self.assertEqual([r1["counts"][key] for key in ("tables","columns","indexes")],[47,580,110])
        tables={cmd[cmd.index("--table-id")+1]:cmd for cmd in r1["commands"][1:]}
        self.assertTrue(all(name.startswith("r1_") for name in tables))
        self.assertIn("r1_account_deletion_requests",tables)
        self.assertIn("mutation_nonce"," ".join(tables["r1_account_generations"]))
        self.assertEqual(plan(*args)["counts"]["columns"],574)

    def test_exact_native_counts(self):
        # A shipping source without v11 has no provisional archive tables:
        # generator always derives available native versions, not a fake superset.
        expected = {8: (35,373),9:(37,388),10:(39,406),11:(41,425)}
        for v in range(8,self.s["version"]+1):
            m=schema.schema_for(v,self.s)
            self.assertEqual((len(m),sum(map(len,m.values()))),expected[v])
        self.assertEqual(len(self.s["storage"]),len(self.s["tables"])+2)
    def test_server_only_and_order(self):
        for t in self.s["storage"]:
            self.assertEqual(t["permissions"],[])
            self.assertTrue(t["rowSecurity"])
            if t["id"] in ("n_revisions","n_seed_intents"):
                continue
            fields={c["key"]:c for c in t["columns"]}
            self.assertTrue(fields["id"]["required"])
            self.assertEqual(fields["book_key"]["type"],"varchar")
            self.assertEqual(fields["seed_key"]["type"],"varchar")
            self.assertEqual(fields["ord"]["type"],"integer")
            types=self.s["tables"][t["id"][2:]]["fields"]
            for field,info in types.items():
                if info["type"]=="int64":
                    self.assertEqual(fields[field]["type"],"bigint")
                if info["type"]=="string" and info["length"]>768:
                    self.assertEqual(fields[field]["type"],"text")
            self.assertIn({"key":"native_identity","type":"unique","attributes":["book_key","seed_key","id"]},t["indexes"])
            self.assertIn({"key":"native_order","type":"unique","attributes":["book_key","seed_key","ord"],"orders":["ASC","ASC","ASC"]},t["indexes"])
    def test_scoped_posting_groups(self):
        tables={x["id"]:x for x in self.s["storage"]}
        for t in ("doc_lines","entries","posting_revisions","asset_lines","payroll_lines"):
            self.assertIn({"key":"document_group","type":"key","attributes":["book_key","seed_key","document_id","id"],"orders":["ASC"]*4},tables["n_"+t]["indexes"])
        if "n_bank_allocations" in tables:
            for parent in ("document_id","invoice_id"):
                self.assertIn({"key":parent+"_group","type":"key","attributes":["book_key","seed_key",parent,"id"],"orders":["ASC"]*4},tables["n_bank_allocations"]["indexes"])
    def test_scoped_draft_reverse_references(self):
        tables={x["id"]:x for x in self.s["storage"]}
        reverse={
            "documents":(("correction_of",),),"entries":(("source_line",),),
            "revision_lines":(("source_line_id",),),"stock_operations":(("document_id",),),
            "reversal_links":(("original_id",),("reversal_id",)),
            "issued_originals":(("document_id",),),"supplier_originals":(("document_id",),),
            "import_document_details":(("document_id",),),"revision_bank_allocations":(("invoice_id",),),
            "import_sources":(("table_name","record_id"),),
        }
        for t,groups in reverse.items():
            for keys in groups:
                self.assertIn({"key":"_".join(keys)+"_ref","type":"key","attributes":["book_key","seed_key",*keys]},tables["n_"+t]["indexes"])
        # Exact generated storage plan must meet conservative 768B key policy.
        from provision_plan import capacity
        self.assertEqual(len(capacity(self.s["storage"])),len(self.s["storage"]))

    def test_old_native_version_never_drops_new_fields(self):
        for t,row,v in [
            ("documents",{"id":1,"bank_transaction":"tx"},8),
            ("revision_bank_allocations",{"id":1},8),
            ("issued_originals",{"id":1},9),
            ("supplier_originals",{"id":1},10),
        ]:
            with self.assertRaises(ValueError):
                schema.validate_row(t,row,v,self.s)
        schema.validate_row("documents",{"id":1,"bank_transaction":"tx"},9,self.s)
    def test_exact_limits(self):
        for v in (-(1<<63),(1<<63)-1,9007199254740993,-9007199254740995):
            schema.validate_row("entries",{"id":1,"amount_minor":v},8,self.s)
        for v in (1<<63,-(1<<63)-1,True,1.0,"9007199254740993"):
            with self.assertRaises(ValueError):
                schema.validate_row("entries",{"id":1,"amount_minor":v},8,self.s)
        for v in (0,-1,1<<31,True):
            with self.assertRaises(ValueError):
                schema.validate_row("entries",{"id":v},8,self.s)
        for v in (float("nan"),float("inf"),False):
            with self.assertRaises(ValueError):
                schema.validate_row("entries",{"id":1,"amount":v},8,self.s)
        schema.validate_row("counterparties",{"id":1,"name":"Ж"*79},8,self.s)
        with self.assertRaises(ValueError):
            schema.validate_row("counterparties",{"id":1,"name":"Ж"*80},8,self.s)
    def test_binary64_native_wire_codec(self):
        for v in ("0","0.0","-0","-0.0",0.0,-0.0):
            n=schema.native_double(v)
            self.assertIs(type(n),int);self.assertEqual(n,0)
        for v in ("1.0","-123.0",1.0,9007199254740992):
            n=schema.native_double(v)
            self.assertIs(type(n),int);self.assertEqual(n,float(v))
        for v in ("0.1","1.2345678901234567","5e-324","1e+17","1.7976931348623157e+308"):
            n=schema.native_double(v)
            self.assertIs(type(n),float);self.assertEqual(n,float(v))
        for v in ("NaN","Inf","1e309",float("nan"),float("inf"),False,9007199254740993,1<<1025,"9007199254740993"):
            with self.assertRaises(ValueError):schema.native_double(v)
        xml=b'<ib orion-version="8"><entries><row id="1" amount="-0.0" amount_minor="9007199254740993"/></entries></ib>'
        row=schema.parse_native(xml,self.s)["tables"]["entries"][0]
        self.assertIs(type(row["amount"]),int);self.assertEqual(row["amount"],0)
        self.assertEqual(row["amount_minor"],9007199254740993)
        with self.assertRaises(ValueError):schema.validate_row("entries",{"id":1,"amount":9007199254740993},8,self.s)
    def test_xml10_text(self):
        for ch in ("\x00","\x01","\x08","\x0b","\x0c","\x1f","\ud800","\udfff","\ufffe","\uffff"):
            with self.assertRaises(ValueError):
                schema.validate_row("counterparties",{"id":1,"name":"bad"+ch},8,self.s)
        schema.validate_row("counterparties",{"id":1,"name":"valid\t\n\r🌍"},8,self.s)
    def test_root_and_duplicates(self):
        for x in (b'<ib orion-version="8" rogue="x"/>',
                  b'<ib orion-version="8" orion-history="6,8"/>',
                  b'<ib orion-version="9"><issued_originals/></ib>',
                  b'<ib orion-version="8"><entries/><entries/></ib>',
                  b'<ib orion-version="8"><entries><row id="1"/><row id="1"/></entries></ib>',
                  b'<ib orion-version="8"><entries><row id="1"><id>2</id></row></entries></ib>',
                  b'<!DOCTYPE ib [<!ENTITY x "x">]><ib orion-version="8"/>'):
            with self.subTest(x=x):
                with self.assertRaises(ValueError):
                    schema.parse_native(x,self.s)

def verify_fixture(path, source_kind):
    b=schema.parse_native(path.read_bytes())
    all_rows=b["tables"]
    if source_kind=="romashka":
        assert "Ромашка" in all_rows["organizations"][0]["name"]
        assert len(all_rows["documents"])==16
        assert len(all_rows["entries"])>0
    else:
        originals=all_rows["supplier_originals"]
        posts={r["id"]:r for r in all_rows["posting_revisions"]}
        for a in originals:
            chunks=sorted((r for r in all_rows["supplier_original_chunks"] if r["original_id"]==a["id"]),key=lambda r:r["ordinal"])
            assert [r["ordinal"] for r in chunks]==list(range(len(chunks)))
            raw=b"".join(base64.b64decode(r["data"],validate=True) for r in chunks)
            assert len(raw)==a["size"] and hashlib.sha256(raw).hexdigest()==a["sha256"]
            assert posts[a["posting_revision_id"]]["document_id"]==a["document_id"]
    print(source_kind,b["root"],sum(map(len,all_rows.values())),"rows")

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--romashka",type=Path)
    p.add_argument("--supplier",type=Path)
    args=p.parse_args()
    if not unittest.main(argv=[__file__],exit=False).result.wasSuccessful():
        raise SystemExit(1)
    if args.romashka:
        verify_fixture(args.romashka,"romashka")
    if args.supplier:
        verify_fixture(args.supplier,"supplier")
