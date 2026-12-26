"""Offline-only protocol v4 reference. Not an Appwrite Function deployment.

The caller supplies an identity verified by the transport, not from request
data. MemoryStore models atomic publication; production requires equivalent
server operations and isolation, not a local mutex or client privileges.
"""
from __future__ import annotations

import hashlib
import hmac
import json
import threading
from collections import Counter
from copy import deepcopy
from pathlib import Path

PROTOCOL = 4
ROWS = 128
MAX_SEGMENT_BYTES = 192 * 1024
MAX_BATCH_SEGMENTS = 4
SCHEMA = json.loads((Path(__file__).resolve().parents[2] / "share/ledger_appwrite_schema.json").read_text())


def canonical(value):
    return json.dumps(value, separators=(",", ":"), sort_keys=True, ensure_ascii=False,
                      allow_nan=False).encode("utf-8")


def sha(value):
    return hashlib.sha256(canonical(value)).hexdigest()


def validate_row(table, row):
    if not isinstance(row, dict) or type(row.get("id")) is not int or row["id"] <= 0:
        raise ValueError("Invalid row identity")
    for field, value in row.items():
        kind = SCHEMA[table].get(field)
        if kind in ("int64", "integer"):
            width = 64 if kind == "int64" else 32
            valid = type(value) is int and -(2 ** (width - 1)) <= value < 2 ** (width - 1)
        elif kind == "double":
            valid = type(value) in (float, int)  # canonical rejects NaN/Inf
        elif kind == "boolean":
            valid = type(value) is bool
        elif kind in ("string", "date"):
            valid = type(value) is str
        else:
            valid = False
        if not valid:
            raise ValueError("Invalid field or type")
    canonical(row)


def validate_segment(table, payload):
    if table not in SCHEMA or type(payload) is not list or not 1 <= len(payload) <= ROWS:
        raise ValueError("Invalid segment")
    if len(canonical(payload)) > MAX_SEGMENT_BYTES:
        raise ValueError("Segment exceeds byte bound")
    for row in payload:
        validate_row(table, row)


def segment_book(book):
    """Client-side proposal only. The server independently verifies all bytes.

    Preserve native array order, not an arbitrary sort by primary key.
    Segments use count/byte limits; a too-large single row is rejected.
    """
    if set(book) - set(SCHEMA):
        raise ValueError("Unsupported table")
    manifest, staged = {}, {}
    for table in sorted(SCHEMA):
        refs, order, buckets = [], [], {}
        for row in book.get(table, []):
            validate_row(table, row)
            rid = row["id"]
            order.append(rid)
            buckets.setdefault((rid - 1) // ROWS, []).append(row)
        if len(set(order)) != len(order):
            raise ValueError("Duplicate native row identity")
        for bucket, rows in sorted(buckets.items()):
            part, part_bytes = [], 2
            def flush():
                if part:
                    digest = sha(part)
                    refs.append({"hash": digest, "count": len(part), "bucket": bucket})
                    staged[(table, digest)] = deepcopy(part)
            # Stable ID ranges don't shift subsequent buckets on insert/delete.
            # Preserve the original native array order separately and verify it.
            for row in sorted(rows, key=lambda x: x["id"]):
                row_bytes = len(canonical(row))
                if row_bytes + 2 > MAX_SEGMENT_BYTES:
                    raise ValueError("Single row exceeds segment size")
                if part and part_bytes + 1 + row_bytes > MAX_SEGMENT_BYTES:
                    flush()
                    part, part_bytes = [], 2
                part_bytes += row_bytes + bool(part)
                part.append(row)
            flush()
        manifest[table] = {"segments": refs, "order": order}
    return manifest, staged


class MemoryStore:
    """Atomic reference state. Each handler request is counted by the test.

    No endpoint, connection, privileged credential, external user or cloud
    resources. A production adapter must replace this with durable CAS and
    rate/size/auth controls under an independently authorized protocol.
    """
    def __init__(self, secret):
        if not isinstance(secret, bytes) or len(secret) < 32:
            raise ValueError("Private server namespace secret required")
        self.secret = secret
        self.segments = {}
        self.heads = {}
        self.revisions = {}
        self.commits = {}
        self.lock = threading.RLock()
        self.requests = Counter()

    def _book(self, principal, book):
        if not principal or type(principal) is not str:
            raise PermissionError("Verified identity required")
        if type(book) is not str or not book or len(book) > 256:
            raise ValueError("Invalid book reference")
        return hmac.new(self.secret, canonical([principal, book]), hashlib.sha256).hexdigest()

    def _head(self, key):
        return self.heads.get(key, 0)

    def head(self, principal, book):
        key = self._book(principal, book)
        with self.lock:
            self.requests["head"] += 1
            return self._head(key)

    def status(self, principal, book, token):
        key = self._book(principal, book)
        with self.lock:
            self.requests["status"] += 1
            return self.commits.get((key, token))

    def missing(self, principal, book, expected, refs):
        key = self._book(principal, book)
        if len(refs) > 128:
            raise ValueError("Missing query bounded")
        with self.lock:
            self.requests["missing"] += 1
            if self._head(key) != expected:
                raise Conflict("Stale head")
            return [r for r in refs if (key, *r) not in self.segments]

    def stage(self, principal, book, expected, segments):
        key = self._book(principal, book)
        if not 1 <= len(segments) <= MAX_BATCH_SEGMENTS:
            raise ValueError("Stage bounded")
        with self.lock:
            self.requests["stage"] += 1
            if self._head(key) != expected:
                raise Conflict("Stale head")
            candidate = {}
            for (table, digest), payload in segments.items():
                validate_segment(table, payload)
                if sha(payload) != digest:
                    raise ValueError("Corrupt segment")
                candidate[(key, table, digest)] = deepcopy(payload)
            # All-or-none per local reference batch. Production must guarantee
            # immutable create-if-absent and inspect an ambiguous acknowledgment.
            for k, payload in candidate.items():
                if k in self.segments and self.segments[k] != payload:
                    raise ValueError("Hash collision")
            self.segments.update(candidate)

    def _read(self, key, manifest):
        if set(manifest) != set(SCHEMA):
            raise ValueError("Missing or unknown manifest tables")
        result = {}
        for table, descriptor in manifest.items():
            if set(descriptor) != {"segments", "order"}:
                raise ValueError("Invalid table descriptor")
            rows = {}
            for ref in descriptor["segments"]:
                if set(ref) != {"hash", "count", "bucket"}:
                    raise ValueError("Invalid segment reference")
                segment = self.segments.get((key, table, ref["hash"]))
                if segment is None:
                    raise ValueError("Missing private segment")
                validate_segment(table, segment)
                if sha(segment) != ref["hash"] or len(segment) != ref["count"]:
                    raise ValueError("Corrupt segment reference")
                for row in segment:
                    rid = row["id"]
                    if rid in rows or (rid - 1) // ROWS != ref["bucket"]:
                        raise ValueError("Duplicate or misplaced native row identity")
                    rows[rid] = deepcopy(row)
            order = descriptor["order"]
            if len(order) != len(rows) or set(order) != set(rows):
                raise ValueError("Invalid native row order")
            result[table] = [rows[rid] for rid in order]
        return result

    def commit(self, principal, book, expected, token, manifest):
        key = self._book(principal, book)
        if type(token) is not str or not token or len(token) > 128:
            raise ValueError("Invalid idempotency key")
        fingerprint = sha([PROTOCOL, expected, manifest])
        with self.lock:
            self.requests["commit"] += 1
            prior = self.commits.get((key, token))
            if prior:
                if prior[0] != fingerprint:
                    raise Conflict("Idempotency key reused for different content")
                return prior[1]
            if self._head(key) != expected:
                raise Conflict("Stale head")
            current = self._read(key, manifest)  # all refs private and verified before visibility
            if expected:
                before = self._read(key, self.revisions[(key, expected)]["manifest"])
                # These are protected audit records, not mutable master data.
                for table in ("posting_revisions", "revision_lines"):
                    after = {row["id"]: row for row in current[table]}
                    if any(after.get(row["id"]) != row for row in before[table]):
                        raise ValueError("Protected posting revision changed or removed")
            revision = expected + 1
            record = {"v": PROTOCOL, "revision": revision, "manifest": deepcopy(manifest)}
            self.revisions[(key, revision)] = record
            self.commits[(key, token)] = (fingerprint, revision)
            self.heads[key] = revision
            return revision

    def read(self, principal, book, revision=None, supported=PROTOCOL):
        key = self._book(principal, book)
        with self.lock:
            self.requests["read"] += 1
            record = self.revisions.get((key, revision if revision is not None else self._head(key)))
            if record is None:
                raise KeyError("Private book not found")
            if supported != record["v"]:
                raise ValueError("Unsupported cloud format; use qualified reader")
            return self._read(key, record["manifest"])


class Conflict(Exception):
    pass


def publish(store, principal, book, expected, token, snapshot, batch=MAX_BATCH_SEGMENTS):
    manifest, all_segments = segment_book(snapshot)
    # A full manifest lookup is CPU/metadata proportional to book size, but
    # only missing segments travel. This reference loads no production data.
    previous = store.status(principal, book, token)
    if previous:
        # Simulates client retry after lost acknowledgment with same proposal.
        # Status is authenticated and scoped to the caller’s private book.
        return store.commit(principal, book, expected, token, manifest), 0
    refs = list(all_segments)
    missing = []
    for i in range(0, len(refs), 128):
        missing.extend(store.missing(principal, book, expected, refs[i:i+128]))
    for i in range(0, len(missing), batch):
        store.stage(principal, book, expected, {r: all_segments[r] for r in missing[i:i + batch]})
    return store.commit(principal, book, expected, token, manifest), len(missing)
