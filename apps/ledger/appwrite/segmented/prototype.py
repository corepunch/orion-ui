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
import struct
import re
from datetime import date
from collections import Counter
from copy import deepcopy
from pathlib import Path

PROTOCOL = 4
ROWS = 128
MAX_SEGMENT_BYTES = 192 * 1024
MAX_BATCH_SEGMENTS = 4
_schema_path = Path(__file__).with_name("ledger_appwrite_schema.json")
if not _schema_path.is_file():
    _schema_path = Path(__file__).resolve().parents[2] / "share/ledger_appwrite_schema.json"
SCHEMA = json.loads(_schema_path.read_text())


def revision_number(n, allow_zero=True):
    if type(n) is not int or not (0 if allow_zero else 1) <= n <= 2147483647:
        raise ValueError("Invalid exact revision number")
    return n


def predecessor_number(n,allow_zero=True):
    if revision_number(n,allow_zero)>=2147483647:raise ValueError("Revision space exhausted")
    return n


def native_id(i, zero=False):
    if type(i) is not int or not (0 if zero else 1)<=i<=2147483647:
        raise ValueError("Invalid native row identity")
    return i


def bucket_id(i):
    if type(i) is not int or not 0<=i<=(2147483647-1)//ROWS:
        raise ValueError("Invalid bucket")
    return i


def require_hash(value):
    if type(value) is not str or not re.fullmatch("[a-f0-9]{64}",value):
        raise ValueError("Invalid content hash")


def reference_shape(ref):
    if type(ref) is not dict or set(ref)!={"hash","count","bucket"}:
        raise ValueError("Invalid segment reference")
    require_hash(ref["hash"]);bucket_id(ref["bucket"])
    if type(ref["count"]) is not int or not 1<=ref["count"]<=ROWS:
        raise ValueError("Invalid segment count")


def manifest_shape(manifest):
    if type(manifest) is not dict or set(manifest)!=set(SCHEMA):
        raise ValueError("Unknown or incomplete manifest tables")
    for desc in manifest.values():
        if type(desc) is not dict or set(desc)!={"segments","order"} or type(desc["segments"]) is not list or type(desc["order"]) is not list:
            raise ValueError("Invalid table descriptor")
        for ref in desc["segments"]:reference_shape(ref)
        for rid in desc["order"]:native_id(rid)
        if len(set(desc["order"]))!=len(desc["order"]):
            raise ValueError("Duplicate native row identity in manifest")


def patch_shape(patch):
    if type(patch) is not dict or set(patch)-set(SCHEMA):
        raise ValueError("Invalid manifest patch")
    for change in patch.values():
        if type(change) is not dict or set(change)-{"buckets","order"} or type(change.get("buckets")) is not list:
            raise ValueError("Invalid table patch")
        for b in change["buckets"]:
            if type(b) is not dict or set(b)!={"bucket","segments"} or type(b["segments"]) is not list:
                raise ValueError("Invalid bucket patch")
            bucket_id(b["bucket"])
            for ref in b["segments"]:reference_shape(ref)
        if "order" in change:
            order=change["order"]
            if type(order) is not dict or set(order)!={"remove","insert"} or type(order["remove"]) is not list or type(order["insert"]) is not list:
                raise ValueError("Invalid order patch")
            for rid in order["remove"]:native_id(rid)
            for x in order["insert"]:
                if type(x) is not dict or set(x)!={"id","after"}:raise ValueError("Invalid order insertion")
                native_id(x["id"]);native_id(x["after"],True)


def strict_loads(raw):
    def pairs(items):
        result={}
        for key,value in items:
            if key in result:raise ValueError("Duplicate JSON field")
            result[key]=value
        return result
    def constant(_):raise ValueError("Non-finite JSON number")
    return json.loads(raw,object_pairs_hook=pairs,parse_constant=constant)

def rpc_shape(operation, request):
    required = {
        "head": set(), "status":{"token"}, "missing":{"expected","refs"},
        "stage":{"expected","segments"}, "stage_delta":{"expected","segments"},
        "commit":{"expected","token","root","manifest"},
        "commit_patch":{"expected","token","root","patch"},
        "manifest":{"revision"}, "segment":{"revision","table","hash"},
    }
    if operation not in required or type(request) is not dict:
        raise ValueError("Invalid RPC")
    if any(k in request for k in ("principal","permissions","owner","book_key","database","tableId")):
        raise PermissionError("Caller may not choose identity, ACL or storage")
    if set(request) != required[operation] | {"book"}:
        raise ValueError("Invalid RPC fields")
    if "expected" in request: predecessor_number(request["expected"])
    if "revision" in request: revision_number(request["revision"],False)
    if "manifest" in request:manifest_shape(request["manifest"])
    if "patch" in request:patch_shape(request["patch"])
    if "token" in request and (type(request["token"]) is not str or not request["token"] or len(request["token"])>128):
        raise ValueError("Invalid receipt token")
    return request

def canonical(value):
    return json.dumps(value, separators=(",", ":"), sort_keys=True, ensure_ascii=False,
                      allow_nan=False).encode("utf-8")


def sha(value):
    return hashlib.sha256(canonical(value)).hexdigest()


def segment_sha(table, rows):
    """Same typed checksum as the shipped Lua provider, including binary64 and
    int64; independent of JSON float formatting or Unicode escaping."""
    h = hashlib.sha256(b"ledger-rows-v2;")
    def token(value):
        h.update(str(len(value)).encode("ascii") + b":" + value)
    for row in rows:
        token(str(len(row)).encode("ascii"))
        for field in sorted(row):
            token(field.encode("utf-8"))
            value = row[field]
            kind = SCHEMA[table][field]
            if kind == "double":
                encoded = struct.pack(">d", float(value) if value else 0.0)
            elif kind == "boolean":
                encoded = b"1" if value else b"0"
            else:
                encoded = str(value).encode("utf-8")
            token(encoded)
    return h.hexdigest()


def validate_row(table, row):
    if not isinstance(row, dict) or type(row.get("id")) is not int or not 1<=row["id"]<=2147483647:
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
                    digest = segment_sha(table, part)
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
        self.wire_rows = 0

    def _book(self, principal, book):
        if not principal or type(principal) is not str:
            raise PermissionError("Verified identity required")
        if type(book) is not str or not book or len(book.encode()) > 256 or any(ord(c)<32 or ord(c)==127 for c in book):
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
        predecessor_number(expected)
        key = self._book(principal, book)
        if len(refs) > 128:
            raise ValueError("Missing query bounded")
        with self.lock:
            self.requests["missing"] += 1
            if self._head(key) != expected:
                raise Conflict("Stale head")
            return [r for r in refs if (key, *r) not in self.segments]

    def stage(self, principal, book, expected, segments):
        predecessor_number(expected)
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
                if segment_sha(table, payload) != digest:
                    raise ValueError("Corrupt segment")
                candidate[(key, table, digest)] = deepcopy(payload)
            # All-or-none per local reference batch. Production must guarantee
            # immutable create-if-absent and inspect an ambiguous acknowledgment.
            for k, payload in candidate.items():
                if k in self.segments and self.segments[k] != payload:
                    raise ValueError("Hash collision")
            self.segments.update(candidate)

    def stage_delta(self, principal, book, expected, records):
        """Apply changed rows to committed stable buckets on the trusted server.
        The client never transmits unchanged existing row bodies."""
        predecessor_number(expected)
        key = self._book(principal, book)
        if not 1 <= len(records) <= MAX_BATCH_SEGMENTS:
            raise ValueError("Delta batch bounded")
        with self.lock:
            if self._head(key) != expected:
                raise Conflict("Stale head")
            prior = self.revisions[(key, expected)]["manifest"] if expected else None
            candidates = {}
            wire_rows = 0
            for record in records:
                if set(record) != {"table", "hash", "bucket", "base_hashes", "remove_ids", "changes"}:
                    raise ValueError("Invalid delta fields")
                table, digest, bucket = record["table"], record["hash"], record["bucket"]
                remove, changes = record["remove_ids"], record["changes"]
                if table not in SCHEMA or type(bucket) is not int or not 0 <= bucket <= (2147483647-1)//ROWS:
                    raise ValueError("Invalid delta table or range")
                if type(remove) is not list or type(changes) is not list or len(remove)>ROWS or len(changes)>ROWS or remove!=sorted(set(remove)) or any(
                    type(i) is not int or i<=0 or (i-1)//ROWS!=bucket for i in remove
                ):
                    raise ValueError("Invalid removed row identity")
                old, base_hashes = {}, []
                if prior:
                    for ref in prior[table]["segments"]:
                        if ref["bucket"] == bucket:
                            base_hashes.append(ref["hash"])
                            payload = self.segments.get((key, table, ref["hash"]))
                            if payload is None or segment_sha(table, payload) != ref["hash"]:
                                raise ValueError("Corrupt committed delta base")
                            old.update((r["id"], r) for r in payload)
                if base_hashes != record["base_hashes"]:
                    raise ValueError("Wrong prior bucket hashes")
                for rid in remove:
                    if rid not in old: raise ValueError("Unknown removed row")
                    del old[rid]
                seen = set()
                for row in changes:
                    validate_row(table, row)
                    rid = row["id"]
                    if (rid-1)//ROWS != bucket or rid in seen or rid in remove:
                        raise ValueError("Unexpected or duplicate changed row")
                    if rid in old and segment_sha(table, [old[rid]]) == segment_sha(table, [row]):
                        raise ValueError("Unchanged row sent in delta")
                    seen.add(rid)
                    old[rid] = row
                candidate = [old[rid] for rid in sorted(old)]
                validate_segment(table,candidate)
                if (table, digest) in candidates:
                    raise ValueError("Duplicate delta segment")
                candidates[(table, digest)] = candidate
                wire_rows += len(changes)
            self.stage(principal, book, expected, candidates)
            self.wire_rows += wire_rows

    def _read(self, key, manifest):
        manifest_shape(manifest)
        result = {}
        for table, descriptor in manifest.items():
            if set(descriptor) != {"segments", "order"}:
                raise ValueError("Invalid table descriptor")
            rows = {}
            for ref in descriptor["segments"]:
                if set(ref) != {"hash", "count", "bucket"} or type(ref["count"]) is not int or not 1<=ref["count"]<=ROWS or type(ref["bucket"]) is not int or not 0<=ref["bucket"]<=(2147483647-1)//ROWS or not isinstance(ref["hash"],str) or not re.fullmatch("[a-f0-9]{64}",ref["hash"]):
                    raise ValueError("Invalid segment reference")
                segment = self.segments.get((key, table, ref["hash"]))
                if segment is None:
                    raise ValueError("Missing private segment")
                validate_segment(table, segment)
                if segment_sha(table, segment) != ref["hash"] or len(segment) != ref["count"]:
                    raise ValueError("Corrupt segment reference")
                for row in segment:
                    rid = row["id"]
                    if rid in rows or (rid - 1) // ROWS != ref["bucket"]:
                        raise ValueError("Duplicate or misplaced native row identity")
                    rows[rid] = deepcopy(row)
            order = descriptor["order"]
            if type(order) is not list or any(type(rid) is not int or not 1<=rid<=2147483647 for rid in order) or len(order) != len(rows) or set(order) != set(rows):
                raise ValueError("Invalid native row order")
            result[table] = [rows[rid] for rid in order]
        return result

    def commit(self, principal, book, expected, token, manifest, root=None):
        predecessor_number(expected)
        key = self._book(principal, book)
        if type(token) is not str or not token or len(token) > 128:
            raise ValueError("Invalid idempotency key")
        root = {"orion-version": "8"} if root is None else root
        if not isinstance(root, dict) or root.get("orion-version") != "8" or set(root) - {"orion-version", "orion-history"} or not all(type(v) is str for v in root.values()):
            raise ValueError("Unsupported native schema")
        fingerprint = sha([PROTOCOL, expected, root, manifest])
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
                # Keep the protected structural audit graph. This is narrower
                # than all native legacy unpost/recalc semantics; unsupported
                # changes fail closed. No country tax logic is duplicated.
                def group(table, predicate, source):
                    return {row["id"]:segment_sha(table,[row]) for row in source[table] if predicate(row)}
                for table in ("posting_revisions","revision_lines","revision_entries","reversal_links","period_closures","stock_operations"):
                    after = group(table,lambda r:True,current)
                    if any(after.get(i)!=h for i,h in group(table,lambda r:True,before).items()):
                        raise ValueError("Protected audit record changed or removed")
                captured = {row["id"] for row in before["posting_revisions"]}
                for table in ("revision_lines","revision_entries"):
                    belongs=lambda row:row.get("revision_id") in captured
                    if group(table,belongs,before)!=group(table,belongs,current):
                        raise ValueError("Captured posting group changed")
                posted = {row["id"] for row in before["documents"] if row.get("posted") is True}
                for table in ("documents","doc_lines","entries","asset_lines","payroll_lines"):
                    belongs=lambda row:(row["id"] if table=="documents" else row.get("document_id")) in posted
                    if group(table,belongs,before)!=group(table,belongs,current):
                        raise ValueError("Prior posted document evidence changed")
                prior_documents={r["id"] for r in before["documents"]}
                if any(r["id"] not in prior_documents and r.get("correction_of",0) for r in current["documents"]):
                    raise ValueError("New correction publication not qualified by protocol 4")
                old_links={r["id"] for r in before["reversal_links"]}
                seen_original,seen_reverse=set(),set()
                for link in current["reversal_links"]:
                    orig,reverse=link.get("original_id"),link.get("reversal_id")
                    if orig in seen_original or reverse in seen_reverse:
                        raise ValueError("Duplicate reversal link")
                    seen_original.add(orig);seen_reverse.add(reverse)
                    if link["id"] not in old_links:
                        # New correction/reversal needs native cross-record
                        # qualification of inverse GL and its own captured post.
                        # Do not let a caller synthesize a superficially valid link.
                        raise ValueError("New reversal publication not qualified by protocol 4")
                def lock_date(rows):
                    if not rows:return ""
                    if len(rows)!=1 or rows[0]["id"]!=1:
                        raise ValueError("Invalid period lock identity")
                    value=rows[0].get("closed_through","")
                    if not value or date.fromisoformat(value).isoformat()!=value:
                        raise ValueError("Invalid period lock date")
                    return value
                start,end=lock_date(before["period_locks"]),lock_date(current["period_locks"])
                if end<start:
                    raise ValueError("Period lock removed or regressed")
                existing={r["id"] for r in before["period_closures"]}
                added=sorted((r for r in current["period_closures"] if r["id"] not in existing),key=lambda r:r["id"])
                if added:
                    raise ValueError("New period close publication not qualified by protocol 4")
                if start!=end:
                    raise ValueError("Period lock differs from close history")
            revision = expected + 1
            record = {"v": PROTOCOL, "revision": revision, "root": deepcopy(root), "manifest": deepcopy(manifest)}
            self.revisions[(key, revision)] = record
            self.commits[(key, token)] = (fingerprint, revision)
            self.heads[key] = revision
            return revision

    def commit_patch(self, principal, book, expected, token, patch, root):
        predecessor_number(expected,False)
        patch_shape(patch)
        key = self._book(principal, book)
        with self.lock:
            previous = self.revisions.get((key, expected))
            if not previous or set(patch) - set(SCHEMA):
                raise ValueError("Unknown predecessor or table")
            next_manifest = deepcopy(previous["manifest"])
            for table, change in patch.items():
                if set(change) - {"buckets", "order"}:
                    raise ValueError("Unknown table patch operation")
                desc = next_manifest[table]
                by_bucket = {}
                for ref in desc["segments"]:
                    by_bucket.setdefault(ref["bucket"], []).append(ref)
                seen = set()
                for bucket in change.get("buckets", []):
                    if set(bucket) != {"bucket","segments"} or type(bucket["bucket"]) is not int or not 0<=bucket["bucket"]<=(2147483647-1)//ROWS or bucket["bucket"] in seen:
                        raise ValueError("Malformed bucket patch")
                    seen.add(bucket["bucket"])
                    if any(r["bucket"] != bucket["bucket"] for r in bucket["segments"]):
                        raise ValueError("Incorrect bucket patch")
                    by_bucket[bucket["bucket"]] = bucket["segments"]
                desc["segments"] = [ref for bucket in sorted(by_bucket) for ref in by_bucket[bucket]]
                if "order" in change:
                    order_change = change["order"]
                    if set(order_change) != {"remove","insert"}:
                        raise ValueError("Malformed row order patch")
                    order = desc["order"]
                    for rid in order_change["remove"]:
                        if type(rid) is not int or rid<=0:raise ValueError("Invalid removed row ID")
                        order.remove(rid)
                    for item in order_change["insert"]:
                        if set(item) != {"id","after"} or type(item["id"]) is not int or item["id"]<=0 or type(item["after"]) is not int or item["after"]<0 or item["id"] in order:
                            raise ValueError("Duplicate or invalid order insertion")
                        i = 0 if item["after"] == 0 else order.index(item["after"]) + 1
                        order.insert(i,item["id"])
            # Existing deterministic full-manifest fingerprint also validates
            # retry equivalence; old predecessor remains accessible after CAS.
            return self.commit(principal,book,expected,token,next_manifest,root)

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

    def manifest(self, principal, book, revision):
        key = self._book(principal, book)
        with self.lock:
            self.requests["manifest"] += 1
            r = self.revisions.get((key, revision))
            if r is None:
                raise KeyError("Private book not found")
            return deepcopy(r)

    def segment(self, principal, book, revision, table, digest):
        key = self._book(principal, book)
        with self.lock:
            self.requests["segment"] += 1
            revision_record = self.revisions.get((key, revision))
            if not revision_record or table not in SCHEMA or not any(
                ref["hash"] == digest for ref in revision_record["manifest"][table]["segments"]
            ):
                raise ValueError("Segment not in a committed private revision")
            payload = self.segments.get((key, table, digest))
            if payload is None or segment_sha(table, payload) != digest:
                raise ValueError("Corrupt committed segment")
            return deepcopy(payload)

    def handle(self, principal, operation, request):
        """Transport boundary: identity comes from verified session context.
        This reference handler is offline and intentionally has no HTTP bind."""
        rpc_shape(operation,request)
        book = request["book"]
        if operation == "head":
            return self.head(principal, book)
        if operation == "status":
            return self.status(principal, book, request["token"]) or False
        if operation == "missing":
            refs = [(r["table"], r["hash"]) for r in request["refs"]]
            return [{"table": t, "hash": h} for t, h in self.missing(principal, book, request["expected"], refs)]
        if operation == "stage":
            records = request["segments"]
            segments = {(r["table"], r["hash"]): r["rows"] for r in records}
            if len(segments) != len(records):
                raise ValueError("Duplicate stage records")
            self.stage(principal, book, request["expected"], segments)
            return True
        if operation == "stage_delta":
            self.stage_delta(principal, book, request["expected"], request["segments"])
            return True
        if operation == "commit":
            return self.commit(principal, book, request["expected"], request["token"], request["manifest"], request["root"])
        if operation == "commit_patch":
            return self.commit_patch(principal, book, request["expected"], request["token"], request["patch"], request["root"])
        if operation == "manifest":
            return self.manifest(principal, book, request["revision"])
        if operation == "segment":
            return self.segment(principal, book, request["revision"], request["table"], request["hash"])
        raise ValueError("Unknown protocol operation")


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
    previous_rows = store.read(principal, book, expected) if expected else {}
    previous_manifest = store.manifest(principal, book, expected)["manifest"] if expected else {}
    previous_refs = {(table, r["hash"]) for table, desc in previous_manifest.items() for r in desc["segments"]}
    old_by_id = {table: {r["id"]: r for r in rows} for table, rows in previous_rows.items()}
    refs = [ref for ref in all_segments if ref not in previous_refs]
    missing = []
    for i in range(0, len(refs), 128):
        missing.extend(store.missing(principal, book, expected, refs[i:i+128]))
    for i in range(0, len(missing), batch):
        records=[]
        for table,digest in missing[i:i+batch]:
            rows = all_segments[(table,digest)]
            old = old_by_id.get(table,{})
            changes = [r for r in rows if r["id"] not in old or segment_sha(table,[r]) != segment_sha(table,[old[r["id"]]])]
            bucket=(rows[0]["id"]-1)//ROWS
            keep={r["id"] for r in rows}
            removes=sorted(rid for rid in old if (rid-1)//ROWS==bucket and rid not in keep)
            bases=[r["hash"] for r in previous_manifest.get(table,{}).get("segments",[]) if r["bucket"]==bucket]
            records.append({"table":table,"hash":digest,"bucket":bucket,"base_hashes":bases,
                            "remove_ids":removes,"changes":changes})
        store.stage_delta(principal, book, expected, records)
    return store.commit(principal, book, expected, token, manifest), len(missing)

class SQLiteReferenceStore:
    """Durable local transaction/CAS witness for the RPC contract only.

    Per-request lock and persisted idempotency receipts survive a process
    restart. This uses a test SQLite file, not deployed Appwrite. It writes
    only newly staged immutable segments/revisions/receipts and changed head.
    Reads reconstruct the reference dictionaries for correctness testing;
    production must perform indexed, bounded server queries instead.
    """
    def __init__(self, path, secret):
        import sqlite3
        self.path, self.secret = path, secret
        with sqlite3.connect(path) as db:
            db.executescript("""
                CREATE TABLE IF NOT EXISTS segments(book TEXT, tab TEXT, digest TEXT, data BLOB,
                    PRIMARY KEY(book,tab,digest));
                CREATE TABLE IF NOT EXISTS revisions(book TEXT, revision INTEGER, data BLOB,
                    PRIMARY KEY(book,revision));
                CREATE TABLE IF NOT EXISTS receipts(book TEXT, token TEXT, digest TEXT, revision INTEGER,
                    PRIMARY KEY(book,token));
                CREATE TABLE IF NOT EXISTS heads(book TEXT PRIMARY KEY, revision INTEGER NOT NULL);
            """)

    def handle(self, principal, operation, request):
        import sqlite3
        with sqlite3.connect(self.path,timeout=10) as db:
            db.execute("BEGIN IMMEDIATE")
            store=MemoryStore(self.secret)
            # Indexed private book scope, never load another account's rows.
            key=store._book(principal,request["book"])
            store.segments={(b,t,h):json.loads(data) for b,t,h,data in db.execute(
                "SELECT book,tab,digest,data FROM segments WHERE book=?", (key,))}
            store.revisions={(b,r):json.loads(data) for b,r,data in db.execute(
                "SELECT book,revision,data FROM revisions WHERE book=?", (key,))}
            store.commits={(b,t):(h,r) for b,t,h,r in db.execute(
                "SELECT book,token,digest,revision FROM receipts WHERE book=?", (key,))}
            before_head=db.execute("SELECT revision FROM heads WHERE book=?", (key,)).fetchone()
            if before_head: store.heads[key]=before_head[0]
            segments=set(store.segments);revisions=set(store.revisions);receipts=set(store.commits)
            result=store.handle(principal,operation,request)
            for k in set(store.segments)-segments:
                db.execute("INSERT INTO segments VALUES (?,?,?,?)",(*k,canonical(store.segments[k])))
            for k in set(store.revisions)-revisions:
                db.execute("INSERT INTO revisions VALUES (?,?,?)",(*k,canonical(store.revisions[k])))
            for k in set(store.commits)-receipts:
                db.execute("INSERT INTO receipts VALUES (?,?,?,?)",(*k,*store.commits[k]))
            after=store._head(key)
            if before_head and before_head[0]!=after:
                updated=db.execute("UPDATE heads SET revision=? WHERE book=? AND revision=?",
                                   (after,key,before_head[0]))
                if updated.rowcount!=1: raise Conflict("Durable CAS conflict")
            elif not before_head and after:
                db.execute("INSERT INTO heads VALUES (?,?)",(key,after))
            return result
