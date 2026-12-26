"""Unprovisioned Appwrite TablesDB backend for protocol 4.

No mutable head, no direct client create permission, no local SQLite in the
Function, and no server key in the Ledger client. A revision row carries its
idempotency receipt; one create publishes both atomically by uniqueness.
"""
from __future__ import annotations

import hashlib
import json
import re
from urllib.parse import urlencode

from prototype import MemoryStore, Conflict, canonical, sha, SCHEMA, MAX_BATCH_SEGMENTS, rpc_shape, strict_loads, manifest_shape, revision_number, require_hash

SEGMENTS = "v4_segments"
REVISIONS = "v4_revisions"


class HTTPFailure(Exception):
    def __init__(self,status):
        self.status=status
        super().__init__(f"Provider HTTP {status}")


def row_id(parts):
    return sha(parts)[:36]


class AppwriteStore:
    """Injected trusted REST request transport. The server derives every ID.

    The current implementation independently reads all referenced rows for
    graph validation at commit, but never scans unrelated books or old
    revisions. Explicit limits prevent an unbounded Function execution.
    """
    def __init__(self, request, database, secret):
        if not re.fullmatch(r"ledger-v4-qualification-[a-zA-Z0-9]{1,12}",database):
            raise ValueError("Isolated protocol4 database required")
        self.request,self.db,self.secret=request,database,secret
        self.read_budget=300
    def _path(self,table,rid=None):
        return f"/tablesdb/{self.db}/tables/{table}/rows"+("/"+rid if rid else "")
    def _get(self,table,rid):
        self.read_budget-=1
        if self.read_budget<0: raise ValueError("Provider validation budget exceeded")
        try:return self.request("GET",self._path(table,rid),None)
        except HTTPFailure as e:
            if e.status==404:return None
            raise
    def _query(self,table,queries):
        self.read_budget-=1
        if self.read_budget<0: raise ValueError("Provider validation budget exceeded")
        q=urlencode([("ttl","0"),("total","false")]+[("queries[]",canonical(x).decode()) for x in queries])
        return self.request("GET",self._path(table)+"?"+q,None)["rows"]
    @staticmethod
    def _equal(field,value):
        return {"method":"equal","attribute":field,"values":[value]}
    @staticmethod
    def _acl(row,book):
        if row.get("book_key")!=book or row.get("$permissions")!=[]:
            raise PermissionError("Invalid private server-owned row")
    def _revision(self,m,key,n):
        if n==0:return
        if type(n) is not int or n<0:raise ValueError("Invalid revision")
        if (key,n) in m.revisions:return
        rid=row_id(["revision",key,n]);r=self._get(REVISIONS,rid)
        if r is None:raise KeyError("Private revision not found")
        self._acl(r,key)
        if r["$id"]!=rid or r["revision"]!=n:raise ValueError("Invalid revision identity")
        record=strict_loads(r["payload"])
        if type(record.get("v")) is not int or record["v"]!=4 or revision_number(record.get("revision"),False)!=n:raise ValueError("Unsupported revision format")
        manifest_shape(record["manifest"])
        m.revisions[key,n]=record
    def _head(self,m,key):
        rows=self._query(REVISIONS,[self._equal("book_key",key),
               {"method":"orderDesc","attribute":"revision"},{"method":"limit","values":[1]}])
        if len(rows)>1:raise ValueError("Invalid head result")
        if rows:
            r=rows[0];self._acl(r,key);n=r["revision"]
            if type(n) is not int or n<1 or r["$id"]!=row_id(["revision",key,n]):
                raise ValueError("Invalid head revision")
            record=strict_loads(r["payload"])
            if type(record.get("v")) is not int or record["v"]!=4 or revision_number(record.get("revision"),False)!=n:raise ValueError("Unsupported head")
            manifest_shape(record["manifest"])
            m.heads[key]=n;m.revisions[key,n]=record
    def _receipt(self,m,key,token):
        if type(token) is not str or not token or len(token)>128:raise ValueError("Invalid receipt token")
        token_digest=sha(token)
        rows=self._query(REVISIONS,[self._equal("book_key",key),self._equal("token_hash",token_digest),
                                   {"method":"limit","values":[2]}])
        if len(rows)>1:raise ValueError("Duplicate receipt")
        if rows:
            r=rows[0];self._acl(r,key)
            n=r["revision"]
            if type(n) is not int or n<1 or r["$id"]!=row_id(["revision",key,n]) or r["token_hash"]!=token_digest:
                raise ValueError("Invalid receipt identity")
            require_hash(r["request_hash"])
            m.commits[key,token]=(r["request_hash"],n)
    def _segment_row(self,m,key,t,digest,r):
        self._acl(r,key)
        rid=row_id(["segment",key,t,digest])
        if r["$id"]!=rid or r["table_name"]!=t or r["digest"]!=digest:raise ValueError("Invalid segment row identity")
        payload=strict_loads(r["payload"])
        from prototype import segment_sha,validate_segment
        validate_segment(t,payload)
        if segment_sha(t,payload)!=digest:raise ValueError("Corrupt immutable segment")
        m.segments[key,t,digest]=payload
    def _validate_reference(self,t,digest):
        if t not in SCHEMA or type(digest) is not str or not re.fullmatch("[a-f0-9]{64}",digest):
            raise ValueError("Invalid segment reference")
    def _segment(self,m,key,t,digest):
        self._validate_reference(t,digest)
        if (key,t,digest) in m.segments:return
        rid=row_id(["segment",key,t,digest]);r=self._get(SEGMENTS,rid)
        if r is not None:self._segment_row(m,key,t,digest,r)
    def _segments(self,m,key,refs):
        # Four payloads maximum per list page. Query the deterministic private
        # segment IDs, never scan a whole table or unrelated staged snapshots.
        pending={}
        for t,digest in refs:
            self._validate_reference(t,digest)
            if (key,t,digest) not in m.segments:
                pending[row_id(["segment",key,t,digest])]=(t,digest)
        ids=sorted(pending)
        for i in range(0,len(ids),4):
            chunk=ids[i:i+4]
            seen=set();cursor=None
            while True:
                queries=[self._equal("book_key",key),
                         {"method":"equal","attribute":"$id","values":chunk},
                         {"method":"orderAsc","attribute":"$id"},
                         {"method":"limit","values":[len(chunk)]}]
                if cursor:queries.append({"method":"cursorAfter","values":[cursor]})
                rows=self._query(SEGMENTS,queries)
                if len(rows)>len(chunk):raise ValueError("Too many segment rows")
                for r in rows:
                    rid=r["$id"]
                    if rid not in chunk or rid in seen:raise ValueError("Unexpected segment row")
                    seen.add(rid);self._segment_row(m,key,*pending[rid],r)
                if not rows or len(seen)==len(chunk):break
                next_cursor=rows[-1]["$id"]
                if cursor and next_cursor<=cursor:raise ValueError("Invalid page cursor")
                cursor=next_cursor
    def _refs(self,m,key,manifest):
        if set(manifest)-set(SCHEMA):raise ValueError("Unsupported table")
        self._segments(m,key,[(t,r["hash"])for t,desc in manifest.items() for r in desc["segments"]])
    def _stage_rows(self,m,key,prior):
        records=[];expected={}
        for k in sorted(set(m.segments)-prior):
            _,table,digest=k
            data={"book_key":key,"table_name":table,"digest":digest,"payload":canonical(m.segments[k]).decode()}
            if len(data["payload"].encode())>192*1024:raise ValueError("Segment exceeds byte bound")
            rid=row_id(["segment",*k])
            records.append({"$id":rid,"$permissions":[],**data})
            expected[k]=m.segments[k]
        if not records:return
        if len(records)>MAX_BATCH_SEGMENTS:raise ValueError("Stage exceeds bound")
        try:
            reply=self.request("POST",self._path(SEGMENTS),{"rows":records})
            rows=reply.get("rows",[])
            if {r.get("$id") for r in rows}!={r["$id"] for r in records}:
                raise ConnectionError("Unconfirmed stage response")
        except (HTTPFailure, TimeoutError, ConnectionError):
            # Server-only atomic bulk create. A conflict or missing reply can
            # be treated as success only if *every* immutable row now matches.
            check=MemoryStore(self.secret)
            for k,rows in expected.items():
                self._segment(check,*k)
                if check.segments.get(k)!=rows:raise Conflict("Stage not acknowledged; retry exact delta")
    def _publish(self,m,key,token,n):
        record=m.revisions[key,n]
        receipt=m.commits[key,token][0]
        data={"book_key":key,"revision":n,"token_hash":sha(token),"request_hash":receipt,
              "payload":canonical(record).decode()}
        if len(data["payload"].encode())>512*1024:raise ValueError("Manifest exceeds qualified request bound")
        rid=row_id(["revision",key,n])
        try:
            reply=self.request("POST",self._path(REVISIONS),{"rowId":rid,"data":data,"permissions":[]})
            if reply.get("$id")!=rid or reply.get("$permissions")!=[] or any(reply.get(k)!=v for k,v in data.items()):
                raise ConnectionError("Unconfirmed publication response")
        except (HTTPFailure, TimeoutError, ConnectionError):
            # A deterministic create + UNIQUE(book_key,token_hash) is the
            # publication point. Never retry a write with unknown outcome.
            check=MemoryStore(self.secret)
            try:self._receipt(check,key,token)
            except (HTTPFailure,TimeoutError,ConnectionError,ValueError):
                raise Conflict("Publication not acknowledged; reopen or retry exact token") from None
            if check.commits.get((key,token))==(receipt,n):return
            raise Conflict("Publication not acknowledged; reopen or retry exact token")
    def handle(self,principal,operation,request):
        rpc_shape(operation,request)
        m=MemoryStore(self.secret);key=m._book(principal,request["book"])
        book=request["book"]
        if operation=="status":
            self._receipt(m,key,request["token"])
            return m.handle(principal,operation,request)
        if operation in ("manifest","segment"):
            self._revision(m,key,request["revision"])
            if operation=="segment":
                t,d=request["table"],request["hash"]
                desc=m.revisions[key,request["revision"]]["manifest"].get(t)
                if not desc or not any(r["hash"]==d for r in desc["segments"]):
                    raise PermissionError("Not a committed private segment")
                self._segment(m,key,t,d)
            return m.handle(principal,operation,request)
        self._head(m,key)
        if operation=="head":return m.handle(principal,operation,request)
        if operation=="missing":
            if m._head(key)!=request["expected"]:raise Conflict("Stale head")
            refs=request["refs"]
            if len(refs)>128:raise ValueError("Missing query bounded")
            self._segments(m,key,[(r["table"],r["hash"]) for r in refs])
            return m.handle(principal,operation,request)
        if operation=="stage_delta":
            expected=request["expected"]
            if m._head(key)!=expected:raise Conflict("Stale head")
            records=request["segments"]
            if not 1<=len(records)<=MAX_BATCH_SEGMENTS:raise ValueError("Stage bounded")
            refs=[]
            for r in records:
                if expected:
                    for ref in m.revisions[key,expected]["manifest"][r["table"]]["segments"]:
                        if ref["bucket"]==r["bucket"]:refs.append((r["table"],ref["hash"]))
                refs.append((r["table"],r["hash"]))
            self._segments(m,key,refs)
            prior=set(m.segments)
            result=m.handle(principal,operation,request)
            self._stage_rows(m,key,prior)
            return result
        if operation in ("commit","commit_patch"):
            expected,token=request["expected"],request["token"]
            self._receipt(m,key,token)
            if expected:self._revision(m,key,expected)
            prior=m.commits.get((key,token))
            if not prior and m._head(key)!=expected:raise Conflict("Stale head")
            # Full graph validation reads only current/predecessor referenced
            # immutable segment IDs and proposed changed segments, not all staging.
            if expected:self._refs(m,key,m.revisions[key,expected]["manifest"])
            if operation=="commit":
                self._refs(m,key,request["manifest"])
            else:
                self._segments(m,key,[(t,r["hash"]) for t,change in request["patch"].items()
                                     for bucket in change.get("buckets",[]) for r in bucket["segments"]])
            n=m.handle(principal,operation,request)
            if not prior:self._publish(m,key,token,n)
            return n
        raise ValueError("Unsupported operation")
