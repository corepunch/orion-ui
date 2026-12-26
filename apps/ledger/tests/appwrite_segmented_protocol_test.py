#!/usr/bin/env python3
"""Offline reference protocol tests; no provision, Appwrite SDK, or network."""
import sys
import unittest
import xml.etree.ElementTree as ET
from copy import deepcopy
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "appwrite/segmented"))
from prototype import MemoryStore, Conflict, PROTOCOL, SCHEMA, publish, segment_book, sha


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
        changed = edited(base)
        s.requests.clear()
        r2, new = publish(s, "user-a", "romashka", r, "edit-note", changed)
        print(f"Romashka draft comment edit: {new} segment {dict(s.requests)}", flush=True)
        self.assertEqual(new, 1)
        self.assertEqual(s.requests["stage"], 1)
        self.assertEqual(s.read("user-a", "romashka", r), base)
        self.assertEqual(s.read("user-a", "romashka", r2), changed)
        self.assertEqual(base["entries"], changed["entries"])

    def test_cross_identity_and_guest(self):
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
        r2, changed_count = publish(self.s, "user-a", "ranges", r, "insert", changed)
        self.assertEqual(changed_count, 1)
        self.assertEqual(self.s.read("user-a", "ranges"), changed)
        del changed["items"][3]
        r3, changed_count = publish(self.s, "user-a", "ranges", r2, "delete", changed)
        self.assertEqual(changed_count, 1)
        changed["items"][0]["name"] = "Edited last"
        r4, changed_count = publish(self.s, "user-a", "ranges", r3, "edit", changed)
        self.assertEqual(changed_count, 1)
        self.assertEqual(self.s.read("user-a", "ranges", r), base)
        self.assertEqual(self.s.read("user-a", "ranges", r4), changed)

    def test_protected_posting_rows(self):
        base = {t: [] for t in SCHEMA}
        base["posting_revisions"] = [{"id": 1, "amount_minor": 100}]
        r, _ = publish(self.s, "user-a", "protected", 0, "base", base)
        changed = deepcopy(base);changed["posting_revisions"][0]["amount_minor"] = 101
        with self.assertRaises(ValueError):
            publish(self.s, "user-a", "protected", r, "tamper", changed)
        self.assertEqual(self.s.read("user-a", "protected"), base)

    def test_exact_int64_targeted(self):
        case = {t: [] for t in SCHEMA}
        case["entries"] = [{"id": 1, "amount_minor": 9007199254740993}]
        publish(self.s, "user-a", "int64-boundary", 0, "exact", case)
        self.assertEqual(self.s.read("user-a", "int64-boundary"), case)

    def test_corruption_type_duplicate_and_versions(self):
        changed = edited(self.book); manifest, segments = segment_book(changed)
        missing = self.s.missing("user-a", "private book", 1, list(segments))
        k = missing[0];bad = deepcopy(segments[k]);bad[0]["id"] = 123456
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
