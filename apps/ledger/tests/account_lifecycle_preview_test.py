#!/usr/bin/env python3
"""Durable, isolated local TablesDB protocol model; no real Appwrite requests."""
from concurrent.futures import ThreadPoolExecutor
from copy import deepcopy
from datetime import datetime, timezone
import json
from pathlib import Path
import sqlite3
import subprocess
import sys
import argparse
import os
import tempfile
import threading
import unittest
from urllib.parse import parse_qs, urlparse

from account_lifecycle_preview import Endpoint, FencedTables, INTENT, PREVIEW, POLICY, PENDING, RECEIPTS, ACCOUNTS
from appwrite_normalized_test import FakeREST, ACCOUNT as BASE_ACCOUNT, sample
from rest import HTTPFailure
from store import digest

NOW = 1798243200.0  # fixed independent synthetic clock, December 2026
ACCOUNT = {**BASE_ACCOUNT,"mfa":False}

def iso(t):
    return datetime.fromtimestamp(t,timezone.utc).isoformat()


def actor(account=ACCOUNT, start=NOW-30, scope="regular_account", **session_fields):
    return deepcopy(account), {"$id":"synthetic-session","userId":account["$id"],"$createdAt":iso(start),
        "expire":iso(NOW+7200),"provider":"email","current":True,"factors":["password"],**session_fields},scope

B = {**ACCOUNT,"$id":"synthetic-b","email":"b@example.invalid"}
RECREATED = {**ACCOUNT,"$createdAt":iso(NOW-60)}
CONFIRM = {"o":INTENT,"policy_version":POLICY,"confirmed":True}


class DurableREST(FakeREST):
    """Existing protocol fixture with persisted storage and staged-row
    conflict detection. SQLite commits state under BEGIN IMMEDIATE; separate
    instances/connections model independent Function executions/restarts.
    Appwrite's actual transaction semantics remain an independent live gate.
    """
    synthetic_only = True
    def __init__(self, path):
        super().__init__()
        self.path = str(path)
        self.before = None
        self.fail_tx_read = False
        self.tx_counts = []
        with sqlite3.connect(self.path) as db:
            db.execute("CREATE TABLE IF NOT EXISTS state (id INTEGER PRIMARY KEY, payload TEXT NOT NULL)")
            db.execute("INSERT OR IGNORE INTO state VALUES(1,?)",(json.dumps({"rows":[],"txs":{},"serial":0}),))

    def _load(self, db):
        state = json.loads(db.execute("SELECT payload FROM state WHERE id=1").fetchone()[0])
        self.rows = {(t,r):v for t,r,v in state["rows"]}
        self.txs,self.serial = state["txs"],state["serial"]

    def _persist(self, db):
        state = {"rows":[[t,r,v] for (t,r),v in self.rows.items()],"txs":self.txs,"serial":self.serial}
        db.execute("UPDATE state SET payload=? WHERE id=1",(json.dumps(state,ensure_ascii=False),))

    def inspect(self):
        with sqlite3.connect(self.path) as con:
            self._load(con)
            return deepcopy(self.rows),deepcopy(self.txs)

    @staticmethod
    def key(op):
        return op["tableId"],op["rowId"]

    def _apply(self, data, op):
        t,r=self.key(op)
        if op["action"]=="create":self._create(data,t,r,op["data"])
        elif op["action"]=="update":
            if (t,r) not in data:raise HTTPFailure(409)
            data[t,r].update(deepcopy(op["data"]))
        else:raise AssertionError("Unexpected destructive action")

    def _transaction(self,method,parts,body):
        if len(parts)==3:
            out=super()._transaction(method,parts,body)
            self.txs[out["$id"]]["baseline"]=[]
            return dict(self.txs[out["$id"]])
        tx=self.txs[parts[3]]
        if method=="POST":
            assert parts[4]=="operations" and tx["status"]=="pending"
            incoming=deepcopy(body["operations"])
            if not 1<=len(incoming) or len(tx["staged"])+len(incoming)>100:raise HTTPFailure(400)
            seen={(t,r) for t,r,_ in tx["baseline"]}
            for op in incoming:
                key=self.key(op)
                if key not in seen:
                    tx["baseline"].append([*key,deepcopy(self.rows.get(key))]);seen.add(key)
            if self.partial_stage:
                self.partial_stage=False;incoming.pop()
            tx["staged"].extend(incoming);tx["operations"]=len(tx["staged"])
            return dict(tx)
        if method=="GET":return dict(tx)
        if body.get("rollback"):
            return super()._transaction(method,parts,body)
        assert body.get("commit") is True and tx["status"]=="pending"
        # A real durable serial transaction compares all touched rows against
        # the snapshot at their first stage; then applies all operations or none.
        try:
            if any(self.rows.get((t,r))!=v for t,r,v in tx["baseline"]):raise HTTPFailure(409)
            staged=deepcopy(self.rows)
            for op in tx["staged"]:self._apply(staged,op)
        except HTTPFailure:
            tx["status"]="failed";raise
        self.rows=staged;tx["status"]="committed"
        self.tx_counts.append(tx["operations"])
        if self.lost_commit:
            self.lost_commit=False
            raise ConnectionError("Synthetic dropped commit acknowledgement")
        return dict(tx)

    def _transaction_row(self, table, row, txid):
        tx=self.txs[txid]
        if tx["status"]!="pending":raise HTTPFailure(409)
        if self.fail_tx_read:raise HTTPFailure(400)
        # Read own writes from the captured staged-row view (even when a
        # concurrent commit changes the live row before this read).
        data={(t,r):deepcopy(v) for t,r,v in tx["baseline"] if v is not None}
        for op in tx["staged"]:
            self._apply(data,op)
        if (table,row) not in data:raise HTTPFailure(404)
        return deepcopy(data[table,row])

    def __call__(self,method,path,body):
        if self.before:self.before(method,path,body)  # race coordination OUTSIDE durable lock
        with sqlite3.connect(self.path,timeout=10,isolation_level=None) as con:
            con.execute("BEGIN IMMEDIATE")
            self._load(con)
            u=urlparse(path); q=parse_qs(u.query); parts=u.path.split("/")
            try:
                if method=="GET" and "transactionId" in q:
                    self.requests.append((method,path,None))
                    assert parts[1:4]==["tablesdb","ledger-normalized-test","tables"] and len(parts)==7
                    out=self._transaction_row(parts[4],parts[6],q["transactionId"][0])
                else:
                    out=super().__call__(method,path,body)
            except (HTTPFailure,ConnectionError):
                # Failed or lost ACK commit state is itself durable.
                self._persist(con);con.execute("COMMIT");raise
            self._persist(con);con.execute("COMMIT")
            return out


class Gate:
    def __init__(self, predicate):
        self.predicate=predicate; self.entered=threading.Event(); self.release=threading.Event();self.hit=False
    def __call__(self,method,path,body):
        if not self.hit and self.predicate(method,path,body):
            self.hit=True;self.entered.set()
            if not self.release.wait(15):raise TimeoutError("Synthetic race timed out")


def touch(m,p,b):
    return m=="POST" and p.endswith("/operations") and len(b.get("operations",[]))==1 and \
        b["operations"][0].get("data",{}).get("mutation_nonce") is not None

def txread(m,p,b):return m=="GET" and "transactionId=" in p

def commit(m,p,b):return m=="PATCH" and p.startswith("/tablesdb/transactions/") and b.get("commit") is True


class Lifecycle(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.addCleanup(self.tmp.cleanup)
        self.path=Path(self.tmp.name)/"synthetic-state.sqlite"
        self.snapshot=deepcopy(NATIVE_SNAPSHOT) if NATIVE_SNAPSHOT is not None else sample();self.actors={"a":actor(),"b":actor(B),"new":actor(RECREATED),
            "stale":actor(start=NOW-301),"guest":actor({**ACCOUNT,"email":""},provider="anonymous"),
            "wrong":actor(userId=B["$id"]),"future":actor(start=NOW+1),"expired":actor(expire=iso(NOW-1)),
            "mfa":actor({**ACCOUNT,"mfa":True},factors=["password"],mfaUpdatedAt=iso(NOW-20)),
            "impersonated":actor({**ACCOUNT,"impersonator":True}),
            "impersonated-id":actor({**ACCOUNT,"impersonator":False,"impersonatorUserId":"operator"}),
            "session-impersonated":actor(impersonatorUserId="operator"),
            "marker-empty":actor({**ACCOUNT,"impersonator":False,"impersonatorUserId":""}),
            "marker-false":actor({**ACCOUNT,"impersonator":False,"impersonatorUserId":False}),
            "marker-zero":actor({**ACCOUNT,"impersonator":False,"impersonatorUserId":0}),
            "marker-object":actor({**ACCOUNT,"impersonator":False,"impersonatorUserId":{}}),
            "session-marker-empty":actor(impersonatorUserId=""),"session-marker-zero":actor(impersonatorUserId=0),
            "capability-null":actor({**ACCOUNT,"impersonator":None}),"capability-string":actor({**ACCOUNT,"impersonator":"false"}),
            "capability-zero":actor({**ACCOUNT,"impersonator":0}),"session-capability-null":actor(impersonator=None),
            "session-capability-true":actor(impersonator=True),
            "ordinary-provider-null":actor({**ACCOUNT,"impersonator":False,"impersonatorUserId":None}),
            "explicit-null-session":actor({**ACCOUNT,"impersonator":False,"impersonatorUserId":None},impersonatorUserId=None),
            "mfa-missing":actor(BASE_ACCOUNT),"mfa-string":actor({**ACCOUNT,"mfa":"invalid"}),
            "mfa-bogus":actor({**ACCOUNT,"mfa":True},factors=["password","bogus"],mfaUpdatedAt=iso(NOW-20)),
            "mfa-custom":actor({**ACCOUNT,"mfa":True},factors=["password","custom"],mfaUpdatedAt=iso(NOW-20)),
            "mfa-recovery":actor({**ACCOUNT,"mfa":True},factors=["password","recoveryCode"],mfaUpdatedAt=iso(NOW-20)),
            "mfa-duplicate":actor({**ACCOUNT,"mfa":True},factors=["password","password"],mfaUpdatedAt=iso(NOW-20)),
            "mfa-stale":actor({**ACCOUNT,"mfa":True},factors=["password","totp"],mfaUpdatedAt=iso(NOW-31)),
            "mfa-future":actor({**ACCOUNT,"mfa":True},factors=["password","totp"],mfaUpdatedAt=iso(NOW+1)),
            "mfa-inconsistent":actor(factors=["password","totp"],mfaUpdatedAt=iso(NOW-20)),
            "mfa-valid":actor({**ACCOUNT,"mfa":True},factors=["password","totp"],mfaUpdatedAt=iso(NOW-20)),
            "internal-demo":actor(scope="internal_demo")}
        self.provider=DurableREST(self.path)
    def endpoint(self,provider=None):
        def verify(proof):
            if proof not in self.actors:raise PermissionError("Invalid proof")
            return deepcopy(self.actors[proof])
        return Endpoint(provider or DurableREST(self.path),verify,lambda:NOW,{digest(self.snapshot)})
    def rpc(self,proof,body,provider=None):return self.endpoint(provider).handle(proof,body)
    def seed(self,proof="a",name="ru-2026:Romashka",provider=None):
        status,out=self.rpc(proof,{"o":"seed","name":name,"t":"seed","snapshot":self.snapshot},provider)
        self.assertEqual(status,200,out);return out["result"]["b"]
    def open(self,proof="a",name="ru-2026:Romashka"):
        return self.rpc(proof,{"o":"open","name":name})
    def edit(self,book,proof="a",token="edit",provider=None,name="Renamed"):
        return self.rpc(proof,{"o":"save","b":book,"r":1,"t":token,"p":[["counterparties",1,"u",{"name":name}]]},provider)
    def data(self):return self.provider.inspect()[0]
    def native(self,book=None):
        return {k:v for k,v in self.data().items() if k[0].startswith("n_") and (book is None or v.get("book_key")==book)}
    def receipts(self):return {k:v for k,v in self.data().items() if k[0]==RECEIPTS}
    def preview(self,proof="a"):
        status,body=self.rpc(proof,{"o":PREVIEW});self.assertEqual(status,200,body)
        self.assertEqual(body["policy_version"],POLICY);self.assertEqual(body["state"],"preview_only")
        return {**CONFIRM,"account_binding":body["account_binding"]}
    def pending(self,proof="a",provider=None):
        status,r=self.rpc(proof,self.preview(proof),provider);self.assertEqual(status,202,r);self.assertEqual(r["state"],"pending_review");return r
    def race(self,work,gate,other):
        blocked=DurableREST(self.path);blocked.before=gate
        with ThreadPoolExecutor(1) as pool:
            f=pool.submit(work,blocked)
            try:
                self.assertTrue(gate.entered.wait(15),"Expected race point was not reached")
                result=other()
            finally:gate.release.set()
            return f.result(timeout=15),result

    def test_explicit_intent_auth_only_no_write_until_confirmed(self):
        intent=self.preview()
        for token in ("invalid","stale","guest","wrong","future","expired","mfa","impersonated","impersonated-id","session-impersonated",
                      "mfa-missing","mfa-string","mfa-bogus","mfa-custom","mfa-recovery","mfa-duplicate","mfa-stale","mfa-future",
                      "mfa-inconsistent","internal-demo","marker-empty","marker-false","marker-zero","marker-object",
                      "session-marker-empty","session-marker-zero","capability-null","capability-string","capability-zero",
                      "session-capability-null","session-capability-true"):
            self.assertIn(self.rpc(token,intent)[0],(401,403),token)
        for body in ({**intent,"confirmed":False},{**intent,"confirmed":1},{**intent,"account_id":B["$id"]},
                     {**intent,"generation":"0"*32},{**intent,"account_binding":"0"*64},{**intent,"policy_version":"old"}):
            self.assertIn(self.rpc("a",body)[0],(400,409),body)
        self.assertEqual(self.data(),{})
        receipt=self.pending();self.assertEqual(self.pending(),receipt)
        self.assertEqual(len(self.receipts()),1)
        self.assertEqual({v["state"] for k,v in self.data().items() if k[0]==ACCOUNTS},{PENDING})
        self.assertEqual(self.native(),{})
        self.assertNotIn("email",str(self.receipts()))
        self.assertNotIn("session",str(self.receipts()))

    def test_actual_provider_null_marker_regular_session(self):
        # Actual disposable provider returns Account.get marker null and
        # capability false, current session omits both. The modeled explicit
        # null session is also a no-impersonation sentinel; other values deny.
        intent=self.preview("ordinary-provider-null");self.assertEqual(self.data(),{})
        self.assertEqual(self.preview("explicit-null-session"),intent)
        status,receipt=self.rpc("ordinary-provider-null",intent);self.assertEqual(status,202)
        self.assertEqual(receipt["state"],"pending_review")
        self.assertEqual(self.rpc("explicit-null-session",intent),(status,receipt))

    def test_fresh_verified_mfa_only_known_second_factor(self):
        intent=self.preview("mfa-valid")
        self.assertEqual(self.data(),{})
        status,receipt=self.rpc("mfa-valid",intent);self.assertEqual(status,202)
        self.assertEqual(receipt["state"],"pending_review")
        self.assertEqual(self.rpc("mfa-valid",intent),(status,receipt))

    def test_account_switch_after_preview_never_inherits_consent(self):
        intent=self.preview("a");self.assertNotEqual(intent,self.preview("b"));self.assertNotEqual(intent,self.preview("new"))
        for proof in ("b","new"):
            status,out=self.rpc(proof,intent);self.assertEqual(status,409);self.assertEqual(out,{"error":"account_changed_review_again"})
        self.assertEqual(self.data(),{})
        receipt=self.pending();self.assertEqual(self.pending(),receipt)

    def test_owner_scope_book_evidence_retained_no_real_erasure(self):
        book=self.seed();other=self.seed("b");self.assertNotEqual(book,other)
        before=self.native();self.assertEqual(self.open()[0],200)
        self.pending();self.assertEqual(self.native(),before)
        self.assertEqual(self.open()[0],403)
        self.assertEqual(self.edit(book)[0],403)
        self.assertEqual(self.rpc("a",{"o":"page","b":book,"r":1,"t":"entries"})[0],403)
        self.assertEqual(self.edit(book,"b")[0],403)
        self.assertEqual(self.open("b")[0],200)
        self.assertEqual(self.edit(other,"b")[0],200)
        self.assertEqual(self.native(book),{k:v for k,v in before.items() if v.get("book_key")==book})
        self.assertEqual(len(self.receipts()),1)

    def test_lost_ack_restart_and_recreated_provider_identity(self):
        old_book=self.seed();before=self.native(old_book)
        p=DurableREST(self.path);p.lost_commit=True
        first=self.pending(provider=p);self.assertFalse(p.lost_commit)
        self.assertEqual(self.pending(),first)
        self.assertEqual(self.native(old_book),before)
        self.assertEqual(len(self.receipts()),1)
        new_book=self.seed("new");self.assertNotEqual(old_book,new_book)
        self.assertEqual(self.rpc("new",{"o":"page","b":old_book,"r":1,"t":"entries"})[0],403)
        new_receipt=self.pending("new");self.assertNotEqual(first["request_id"],new_receipt["request_id"])
        self.assertEqual(len(self.receipts()),2)
        self.assertEqual(self.pending(),first)

    def test_save_fenced_before_touch_after_touch_before_commit(self):
        for point in (touch,txread,commit):
            with self.subTest(point=point.__name__), tempfile.TemporaryDirectory() as d:
                self.path=Path(d)/"state.sqlite";self.provider=DurableREST(self.path)
                book=self.seed();before=self.native(book)
                (status,_),receipt=self.race(lambda p:self.edit(book,provider=p),Gate(point),self.pending)
                self.assertIn(status,(403,409,503));self.assertEqual(receipt["state"],"pending_review")
                self.assertEqual(self.native(book),before)
                self.assertEqual(self.open()[0],403)
                self.assertEqual(self.pending(),receipt)
                _,txs=self.provider.inspect();self.assertTrue(any(x["status"] in ("rolled_back","failed") for x in txs.values()))

    def test_publish_wins_then_deletion_reauth_retry(self):
        book=self.seed();before=self.native(book)
        intent=self.preview()
        (status,_),edit=self.race(lambda p:self.rpc("a",intent,p),Gate(commit),lambda:self.edit(book))
        self.assertEqual(edit[0],200);self.assertEqual(status,409)
        self.assertEqual(self.receipts(),{})
        self.assertNotEqual(self.native(book),before)
        self.assertEqual(self.open()[1]["result"]["r"],2)
        receipt=self.pending();self.assertEqual(self.pending(),receipt)
        self.assertEqual(self.open()[0],403)

    def test_seed_staged_before_fence_never_publishes(self):
        # Block on the second-stage call that would create the seed revision.
        # Seed rows already committed via fenced batches are retained for the
        # future reviewed inventory/cleanup, not published after deletion.
        def final_seed(m,p,b):
            return m=="POST" and p.endswith("/operations") and any(o["tableId"]=="n_revisions" for o in b["operations"])
        def start(p):return self.rpc("a",{"o":"seed","name":"ru-2026:Romashka","t":"seed","snapshot":self.snapshot},p)
        seen={}
        def fence():
            seen.update(self.native());self.assertTrue(seen)
            self.assertFalse(any(t=="n_revisions" for t,_ in seen))
            return self.pending()
        (status,_),_=self.race(start,Gate(final_seed),fence)
        self.assertIn(status,(403,409,503));self.assertEqual(self.native(),seen)
        self.assertEqual(self.open()[0],403)

    def test_save_lost_ack_before_fence_and_replay_after_fence(self):
        book=self.seed();p=DurableREST(self.path);p.lost_commit=True
        status,out=self.edit(book,provider=p)
        self.assertEqual(status,200);self.assertFalse(p.lost_commit);self.assertEqual(out["result"]["r"],2)
        self.assertEqual(self.edit(book),(status,out))
        before=self.native(book);self.pending()
        self.assertEqual(self.edit(book)[0],403);self.assertEqual(self.native(book),before)

    def test_transaction_read_unavailable_fails_closed(self):
        book=self.seed();before=self.native(book)
        p=DurableREST(self.path);p.fail_tx_read=True
        self.assertEqual(self.edit(book,provider=p)[0],503)
        self.assertEqual(self.native(book),before)
        self.assertEqual(self.receipts(),{})
        _,txs=self.provider.inspect();self.assertTrue(any(x["status"]=="rolled_back" for x in txs.values()))

    def test_deletion_wins_during_inflight_book_read_no_response_data(self):
        book=self.seed();before=self.native(book)
        def native_read(m,p,b):return m=="GET" and "/tables/n_entries/rows?" in p
        work=lambda p:self.rpc("a",{"o":"open","name":"ru-2026:Romashka"},p)
        (status,out),receipt=self.race(work,Gate(native_read),self.pending)
        self.assertEqual(status,403);self.assertEqual(out,{"error":"permission_denied"})
        self.assertEqual(self.native(book),before);self.assertEqual(self.pending(),receipt)

    def test_concurrent_deletion_requests_same_receipt(self):
        self.seed();intent=self.preview();(status,out),other=self.race(lambda p:self.rpc("a",intent,p),Gate(commit),self.pending)
        self.assertEqual(status,202);self.assertEqual(out,other);self.assertEqual(len(self.receipts()),1)

    def test_concurrent_bootstrap_without_book_same_receipt(self):
        intent=self.preview()
        def generation_create(m,p,b):return m=="POST" and p.endswith("/tables/account_generations/rows")
        (status,out),other=self.race(lambda p:self.rpc("a",intent,p),Gate(generation_create),self.pending)
        self.assertEqual(status,202);self.assertEqual(out,other);self.assertEqual(len(self.receipts()),1)
        self.assertEqual(len([v for k,v in self.data().items() if k[0]==ACCOUNTS]),1)

    def test_partial_touch_never_commits(self):
        book=self.seed();before=self.native(book);p=DurableREST(self.path);p.partial_stage=True
        self.assertIn(self.edit(book,provider=p)[0],(403,503));self.assertEqual(self.native(book),before)
        _,txs=self.provider.inspect();self.assertTrue(any(x["status"]=="rolled_back" for x in txs.values()))

    def test_native_intent_connected_to_isolated_endpoint(self):
        if NATIVE_BINARY is None:
            self.skipTest("Supply --native-bin to qualify the actual native modal intent")
        book=self.seed();original=self.native(book);intent=self.preview()
        def native(mode):
            child=subprocess.run([str(NATIVE_BINARY),"--emit-intent",mode,intent["account_binding"]],cwd=Path(__file__).resolve().parents[3],
                                 capture_output=True,text=True,timeout=30,check=True,
                                 env={k:v for k,v in os.environ.items() if k not in ("DISPLAY","WAYLAND_DISPLAY")})
            return json.loads(child.stdout)
        for mode in ("escape","unchecked","export","close"):
            self.assertIsNone(native(mode));self.assertEqual(self.receipts(),{})
        body=native("confirm");self.assertEqual(body,intent)
        # The exact UI intent is consumed by the server, which independently
        # obtains verified auth metadata; even this confirmed body is denied
        # under stale authentication and has no access to another principal.
        self.assertEqual(self.rpc("stale",body)[0],403);self.assertEqual(self.rpc("b",body)[0],409);self.assertEqual(self.receipts(),{})
        status,receipt=self.rpc("a",body);self.assertEqual(status,202);self.assertEqual(receipt["state"],"pending_review")
        self.assertEqual(self.native(book),original);self.assertEqual(self.open()[0],403)
        self.assertEqual(self.rpc("a",body),(status,receipt))

    def test_operation_budget_reserves_fence_without_history_growth(self):
        book=self.seed();before=self.data();p=DurableREST(self.path)
        db=FencedTables(p,ACCOUNT)
        with self.assertRaises(ValueError):
            db.atomic([("create","books",str(i),{}) for i in range(100)])
        self.assertEqual(self.data(),before)
        self.assertEqual(self.edit(book,provider=p)[0],200)
        after=self.data();self.assertEqual(len(after),len(before)+1)  # one native revision, no per-write metadata row
        self.assertEqual(p.tx_counts,[3])  # generation touch, field update, receipt
        self.assertEqual(len(self.receipts()),0)


NATIVE_BINARY = None
NATIVE_SNAPSHOT = None

def native_posted_sample(binary):
    root=Path(__file__).resolve().parents[3]
    schema=root/"apps/ledger/appwrite/normalized/schema.json"
    with tempfile.TemporaryDirectory(prefix="ledger-lifecycle-reviewed-native-") as temporary:
        capture=Path(temporary)/"typed.json";posted=Path(temporary)/"posted.xml"
        env={k:v for k,v in os.environ.items() if k not in ("DISPLAY","WAYLAND_DISPLAY")}
        env.update(LEDGER_ROMASHKA_TEST_CAPTURE=str(capture),LEDGER_ROMASHKA_TEST_MATERIALIZED=str(posted),
                   LEDGER_ROMASHKA_TEST_SCHEMA=str(schema),LEDGER_ROMASHKA_TEST_FIXTURE_ONLY="1")
        witness=subprocess.run([str(binary),"--materialize-reviewed-fixture"],cwd=root,env=env,capture_output=True,text=True,timeout=60,check=True)
        approved=json.loads(capture.read_text());pin=digest(approved)
        package=Path(temporary)/"package"
        subprocess.run([sys.executable,"-B",str(schema.with_name("package_function.py")),str(package),
                       "--source",str(root/"apps/ledger/ledger.orion"),"--reviewed-profile","ru-2026","--reviewed-example",str(posted),"--reviewed-digest",pin],
                       cwd=root,capture_output=True,text=True,check=True,timeout=60)
        parsed=json.loads((package/"reviewed-example.json").read_bytes())
        if digest(parsed)!=pin or parsed!=approved:raise ValueError("Native approved fixture changed")
        rows=sum(len(v)for v in approved["tables"].values())
        print(f"Native posted Romashka approval SHA {pin}; {rows} rows, {len(approved['tables']['documents'])} docs, {len(approved['tables']['entries'])} GL entries",flush=True)
        return approved

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--native-bin",type=Path)
    parser.add_argument("--romashka-bin",type=Path,help="Independently materialize actual posted native Romashka for all scenarios")
    args=parser.parse_args()
    if args.native_bin:
        NATIVE_BINARY=args.native_bin.resolve()
        if not NATIVE_BINARY.is_file():parser.error("Native test binary missing")
    if args.romashka_bin:
        if not args.romashka_bin.is_file():parser.error("Native Romashka binary missing")
        NATIVE_SNAPSHOT=native_posted_sample(args.romashka_bin.resolve())
    unittest.main(argv=[__file__],verbosity=2)
