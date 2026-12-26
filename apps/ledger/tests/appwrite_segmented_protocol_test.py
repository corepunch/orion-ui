#!/usr/bin/env python3
"""Offline reference protocol tests; no provision, Appwrite SDK, or network."""
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from copy import deepcopy
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "appwrite/segmented"))
from prototype import MemoryStore, SQLiteReferenceStore, Conflict, PROTOCOL, SCHEMA, publish, segment_book, sha


def fixture(_unused=None):
    """Use the existing checked-in internal example, not generated invoices."""
    source = Path(__file__).resolve().parents[1] / "share/configurations/ru-2026/demo.xml"
    book = {t: [] for t in SCHEMA}
    for table in ET.parse(source).getroot():
        for element in table:
            row = {}
            for field, raw in element.attrib.items():
                kind = SCHEMA[table.tag][field]
                if kind in ("int64", "integer"):
                    value = int(raw)
                elif kind == "double":
                    value = float(raw)
                elif kind == "boolean":
                    assert raw in ("0", "1", "true", "false")
                    value = raw in ("1", "true")
                else:
                    value = raw
                row[field] = value
            book[table.tag].append(row)
    assert 'Ромашка' in book["organizations"][0]["name"]
    return book


def edited(book, value="Private review note"):
    result = deepcopy(book)
    draft = next(row for row in result["documents"] if not row.get("posted", False))
    draft["comment"] = value
    return result


class ProtocolTest(unittest.TestCase):
    def setUp(self):
        self.s = MemoryStore(b"synthetic-only-test-secret-00000")
        self.book = fixture(10)
        self.rev, _ = publish(self.s, "user-a", "private book", 0, "initial", self.book)

    def test_romashka_and_reopen(self):
        s = MemoryStore(b"synthetic-only-test-secret-00000")
        base = fixture()
        r, staged = publish(s, "user-a", "romashka", 0, "initial", base)
        print(f"Romashka initial: {sum(map(len,base.values()))} rows, {staged} segments {dict(s.requests)}", flush=True)
        self.assertEqual(s.read("user-a", "romashka"), base)
        self.assertEqual(s.wire_rows, 68)
        changed = edited(base)
        s.requests.clear()
        wire_before=s.wire_rows
        r2, new = publish(s, "user-a", "romashka", r, "edit-note", changed)
        print(f"Romashka draft comment edit: {new} segment, {s.wire_rows-wire_before} row transmitted {dict(s.requests)}", flush=True)
        self.assertEqual(s.wire_rows-wire_before, 1)
        self.assertEqual(new, 1)
        self.assertEqual(s.requests["stage"], 1)
        self.assertEqual(s.read("user-a", "romashka", r), base)
        self.assertEqual(s.read("user-a", "romashka", r2), changed)
        self.assertEqual(base["entries"], changed["entries"])

    def test_cross_identity_and_guest(self):
        with self.assertRaises(PermissionError): self.s.handle("user-b","head",{"book":"private book","principal":"user-a"})
        with self.assertRaises(PermissionError): self.s.handle("user-b","head",{"book":"private book","permissions":[]})
        for principal in (None, ""):
            with self.assertRaises(PermissionError): self.s.head(principal, "private book")
        manifest, segments = segment_book(self.book)
        with self.assertRaises(KeyError): self.s.read("user-b", "private book")
        with self.assertRaises(ValueError): self.s.commit("user-b", "private book", 0, "forge", manifest)
        self.assertEqual(self.s.head("user-b", "private book"), 0)
        self.assertEqual(self.s.read("user-a", "private book"), self.book)
        # The same content can be uploaded by B, but is a separate private book.
        publish(self.s, "user-b", "private book", 0, "initial", self.book)
        self.assertEqual(self.s.read("user-b", "private book"), self.book)

    def test_stale_partial_and_lost_ack(self):
        changed = edited(self.book); changed["organizations"][0]["accountant"]="Synthetic reviewer"; manifest, segments = segment_book(changed)
        missing = self.s.missing("user-a", "private book", 1, list(segments))
        self.s.stage("user-a", "private book", 1, {missing[0]: segments[missing[0]]})
        with self.assertRaises(ValueError): self.s.commit("user-a", "private book", 1, "append", manifest)
        self.assertEqual(self.s.read("user-a", "private book"), self.book)
        r, _ = publish(self.s, "user-a", "private book", 1, "append", changed)
        # Drop the reply; exact retry returns the saved revision without staging.
        before = len(self.s.segments)
        again, staged = publish(self.s, "user-a", "private book", 1, "append", changed)
        self.assertEqual((r, again, staged, len(self.s.segments)), (2, 2, 0, before))
        with self.assertRaises(Conflict): publish(self.s, "user-a", "private book", 1, "append", edited(self.book, "Different note"))
        with self.assertRaises(Conflict): publish(self.s, "user-a", "private book", 1, "stale", edited(self.book, "Different note"))
        self.assertEqual(self.s.read("user-a", "private book"), changed)

    def test_stable_ranges_and_order(self):
        base = {t: [] for t in SCHEMA}
        base["items"] = [{"id": 257, "name": "Last"}, {"id": 1, "name": "First"},
                         {"id": 129, "name": "Middle"}, {"id": 130, "name": "Neighbor"}]
        r, _ = publish(self.s, "user-a", "ranges", 0, "base", base)
        changed = deepcopy(base)
        changed["items"].insert(2, {"id": 128, "name": "Inserted"})
        wire=self.s.wire_rows
        r2, changed_count = publish(self.s, "user-a", "ranges", r, "insert", changed)
        self.assertEqual(self.s.wire_rows-wire,1)
        self.assertEqual(changed_count, 1)
        self.assertEqual(self.s.read("user-a", "ranges"), changed)
        del changed["items"][3]
        wire=self.s.wire_rows
        r3, changed_count = publish(self.s, "user-a", "ranges", r2, "delete", changed)
        self.assertEqual(self.s.wire_rows-wire,0)
        self.assertEqual(changed_count, 1)
        changed["items"][0]["name"] = "Edited last"
        wire=self.s.wire_rows
        r4, changed_count = publish(self.s, "user-a", "ranges", r3, "edit", changed)
        self.assertEqual(self.s.wire_rows-wire,1)
        self.assertEqual(changed_count, 1)
        self.assertEqual(self.s.read("user-a", "ranges", r), base)
        self.assertEqual(self.s.read("user-a", "ranges", r4), changed)

    def test_protected_posting_rows(self):
        base = {t: [] for t in SCHEMA}
        base["posting_revisions"] = [{"id": 1, "amount_minor": 100}]
        base["revision_entries"] = [{"id":1,"revision_id":1,"amount_minor":100}]
        base["revision_lines"] = [{"id":1,"revision_id":1,"amount_minor":100}]
        base["reversal_links"] = [{"id":1,"original_id":1,"reversal_id":2,"revision_id":1}]
        r, _ = publish(self.s, "user-a", "protected", 0, "base", base)
        changed = deepcopy(base);changed["posting_revisions"][0]["amount_minor"] = 101
        with self.assertRaises(ValueError):
            publish(self.s, "user-a", "protected", r, "tamper", changed)
        self.assertEqual(self.s.read("user-a", "protected"), base)
        for t in ("revision_entries","revision_lines","reversal_links"):
            changed=deepcopy(base);changed[t]=[]
            with self.assertRaises(ValueError):
                publish(self.s,"user-a","protected",r,"remove-"+t,changed)
            self.assertEqual(self.s.read("user-a","protected"),base)

    def test_protected_graph_and_period_lock(self):
        base={t:[] for t in SCHEMA}
        base["documents"]=[{"id":1,"posted":True}]
        base["entries"]=[{"id":1,"document_id":1,"exact_money":True,"amount_minor":100}]
        base["posting_revisions"]=[{"id":1,"document_id":1,"action":"post"}]
        base["revision_entries"]=[{"id":1,"revision_id":1,"amount_minor":100}]
        base["revision_lines"]=[{"id":1,"revision_id":1,"amount_minor":100}]
        r,_=publish(self.s,"user-a","graph",0,"base",base)
        for t,extra in (("entries",{"id":2,"document_id":1,"amount_minor":1}),
                        ("revision_entries",{"id":2,"revision_id":1,"amount_minor":1}),
                        ("revision_lines",{"id":2,"revision_id":1,"amount_minor":1})):
            changed=deepcopy(base);changed[t].append(extra)
            with self.assertRaises(ValueError):publish(self.s,"user-a","graph",r,"append-"+t,changed)
            self.assertEqual(self.s.read("user-a","graph"),base)
        correction=deepcopy(base)
        correction["documents"].append({"id":2,"posted":True,"correction_of":1})
        correction["entries"].append({"id":2,"document_id":2,"amount_minor":100})
        correction["posting_revisions"].append({"id":2,"document_id":2,"action":"post"})
        correction["reversal_links"].append({"id":1,"original_id":1,"reversal_id":2,"revision_id":1})
        with self.assertRaises(ValueError):
            publish(self.s,"user-a","graph",r,"unqualified-reversal",correction)
        self.assertEqual(self.s.read("user-a","graph"),base)
        closed=deepcopy(base)
        closed["period_locks"]=[{"id":1,"closed_through":"2026-03-31"}]
        with self.assertRaises(ValueError):publish(self.s,"user-a","graph",r,"missing-close-history",closed)
        closed["period_closures"]=[{"id":1,"closed_through":"2026-03-31","previous_through":"","actor":"synthetic","recorded_utc":"2026-04-01T00:00:00Z"}]
        with self.assertRaises(ValueError):publish(self.s,"user-a","graph",r,"unqualified-close",closed)
        # Existing closed book history may be imported/reopened, but later
        # deletion/regression is forbidden; migration itself is unqualified.
        r3,_=publish(self.s,"user-a","closed-graph",0,"base",closed)
        for kind in ("delete","regress"):
            invalid=deepcopy(closed)
            if kind=="delete":invalid["period_locks"]=[]
            else:invalid["period_locks"][0]["closed_through"]="2026-01-31"
            with self.assertRaises(ValueError):publish(self.s,"user-a","closed-graph",r3,kind,invalid)
        self.assertEqual(self.s.read("user-a","closed-graph"),closed)

    def test_native_generation_gate(self):
        manifest, _ = segment_book(self.book)
        for version in ("9","10","11"):
            before=len(self.s.segments)
            with self.assertRaises(ValueError):
                self.s.commit("user-a","private book",1,"unknown-schema-"+version,
                              manifest,{"orion-version":version})
            self.assertEqual(self.s.head("user-a","private book"),1)
            self.assertEqual(len(self.s.segments),before)
        book=deepcopy(self.book);book["bank_allocations"]=[{"id":1}]
        with self.assertRaises(ValueError): segment_book(book)

    def test_durable_commit_receipt_restart_and_patch(self):
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/"synthetic.sqlite"
            secret=b"synthetic-only-test-secret-00000"
            store=SQLiteReferenceStore(path,secret)
            book=fixture(); manifest,segments=segment_book(book)
            call=lambda op, data: store.handle("user-a",op,{"book":"romashka",**data})
            refs=list(segments)
            for i in range(0,len(refs),4):
                records=[]
                for t,h in refs[i:i+4]:
                    rows=segments[(t,h)]
                    records.append({"table":t,"hash":h,"bucket":(rows[0]["id"]-1)//128,
                                    "base_hashes":[],"remove_ids":[],"changes":rows})
                self.assertTrue(call("stage_delta",{"expected":0,"segments":records}))
            initial={"expected":0,"token":"initial","manifest":manifest,"root":{"orion-version":"8"}}
            self.assertEqual(call("commit",initial),1)
            changed=edited(book);new_manifest,new_segments=segment_book(changed)
            old_ref=manifest["documents"]["segments"][0]
            new_ref=new_manifest["documents"]["segments"][0]
            changed_row=next(row for row in changed["documents"] if row not in book["documents"])
            patch={"documents":{"buckets":[{"bucket":old_ref["bucket"],"segments":[new_ref]}]}}
            delta={"table":"documents","hash":new_ref["hash"],"bucket":new_ref["bucket"],
                   "base_hashes":[old_ref["hash"]],"remove_ids":[],"changes":[changed_row]}
            self.assertTrue(call("stage_delta",{"expected":1,"segments":[delta]}))
            self.assertEqual(call("head",{}),1)
            request={"expected":1,"token":"edit","patch":patch,"root":{"orion-version":"8"}}
            self.assertEqual(call("commit_patch",request),2)
            # Discard response and all process-local server state.
            store=SQLiteReferenceStore(path,secret)
            self.assertEqual(call("commit_patch",request),2)
            self.assertEqual(call("head",{}),2)
            with self.assertRaises(Conflict):call("commit_patch",{**request,"token":"different"})
            self.assertEqual(call("manifest",{"revision":1})["manifest"],manifest)
            self.assertEqual(call("manifest",{"revision":2})["manifest"],new_manifest)
            self.assertEqual(store.handle("user-b","head",{"book":"romashka"}),0)
            # The reopened exact rows are the old/new private committed payloads.
            self.assertEqual(call("segment",{"revision":2,"table":"documents","hash":new_ref["hash"]}),
                             new_segments[("documents",new_ref["hash"])])

    def test_exact_int64_targeted(self):
        case = {t: [] for t in SCHEMA}
        case["entries"] = [{"id": 1, "amount_minor": 9007199254740993}]
        publish(self.s, "user-a", "int64-boundary", 0, "exact", case)
        self.assertEqual(self.s.read("user-a", "int64-boundary"), case)

    def test_corruption_type_duplicate_and_versions(self):
        changed = edited(self.book); manifest, segments = segment_book(changed)
        missing = self.s.missing("user-a", "private book", 1, list(segments))
        k = missing[0];bad = deepcopy(segments[k]);bad[0]["id"] = 123456
        tab,d=k
        old=self.book[tab][0]
        with self.assertRaises(ValueError):
            self.s.stage_delta("user-a","private book",1,[{"table":tab,"hash":d,"bucket":(old["id"]-1)//128,"base_hashes":[],"remove_ids":[],"changes":[old]}])

        with self.assertRaises(ValueError): self.s.stage("user-a", "private book", 1, {k: bad})
        with self.assertRaises(ValueError): self.s.stage("user-a", "private book", 1,
                                                       {("documents", sha([{"id": 1, "total_minor": 1.5}])):
                                                        [{"id": 1, "total_minor": 1.5}]})
        corrupt = deepcopy(changed);corrupt["documents"].append(corrupt["documents"][0])
        with self.assertRaises(ValueError): publish(self.s, "user-a", "private book", 1, "duplicate", corrupt)
        for v in (2, 3):
            with self.assertRaises(ValueError): self.s.read("user-a", "private book", supported=v)
        self.assertEqual(self.s.head("user-a", "private book"), 1)
        key = self.s._book("user-a", "private book")
        record = self.s.revisions[(key, 1)]
        digest = record["manifest"]["documents"]["segments"][0]["hash"]
        self.s.segments[(key, "documents", digest)][0]["number"] = "corrupted"
        with self.assertRaises(ValueError): self.s.read("user-a", "private book")


if __name__ == "__main__":
    unittest.main()
