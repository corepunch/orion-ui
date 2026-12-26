"""Private, bounded proof of trusted native intent -> typed cloud transaction.

No Function dispatch or credentials. Uses the real normalized Store/Tables
transaction and only a disposable synthetic process, never a retained book.
"""
from __future__ import annotations

import argparse
import base64
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import threading
from copy import deepcopy
from datetime import date
import hashlib
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET

from appwrite_normalized_test import APP, ACCOUNT, FakeREST
from schema import parse_native
from store import Store, Conflict, Unresolved, canonical, digest, rid, integer, token
from rest import Tables
from registry import Registry

MAX_ROWS = 256  # Whole-book materialization is allowed in this synthetic proof ONLY.
MAX_BYTES = 128 * 1024
MAX_DATA_OPS = 99
PROFILE = "nz-2026"


def as_native(snapshot):
    root = ET.Element("ib", snapshot["root"])
    for table, rows in snapshot["tables"].items():
        group = ET.SubElement(root, table)
        # Native parser uses table IDs, not this placeholder element name.
        for row in rows:
            ET.SubElement(group, "row", {
                k: ("1" if v else "0") if type(v) is bool else str(v)
                for k, v in row.items()
            })
    output = ET.tostring(root, encoding="utf-8", xml_declaration=True)
    if len(output) > MAX_BYTES or sum(map(len, snapshot["tables"].values())) > MAX_ROWS:
        raise ValueError("Synthetic full-book prototype bound exceeded")
    return output


def compute(runner, snapshot, intent, actor):
    """Server-only launcher. No executable, file path, script, GL or XML in intent."""
    with tempfile.TemporaryDirectory(prefix="ledger-trusted-intent-") as directory:
        book = Path(directory) / "infobase.xml"
        book.write_bytes(as_native(snapshot))
        args = [str(runner), "--config", PROFILE, "--share", str(APP/"share"),
                "--data", directory, "--write", "--trusted-intent", intent["op"],
                "--document-id", str(intent["document"]), "--verified-actor", actor]
        if intent["op"] == "issue-original":
            args += ["--form-id", "3"]
        elif intent["op"] == "cancel-unpaid":
            args += ["--event-date", intent["event"], "--reason", intent["reason"]]
        p = subprocess.run(args, cwd=directory, capture_output=True, timeout=15, check=False)
        if p.returncode:
            raise ValueError("Trusted native engine rejected intent")
        raw = book.read_bytes()
        if len(raw) > MAX_BYTES:
            raise ValueError("Native result exceeds proof bound")
        return parse_native(raw)


def rows(snapshot, table):
    return snapshot["tables"].get(table, [])


def one(items):
    if len(items) != 1:
        raise ValueError("Expected complete unique graph record")
    return items[0]


def check_archive(snapshot, archive):
    chunks = sorted((x for x in rows(snapshot, "issued_original_chunks")
                     if x["original_id"] == archive["id"]), key=lambda x:x["ordinal"])
    if [x["ordinal"] for x in chunks] != list(range(len(chunks))):
        raise ValueError("Archive chunk sequence incomplete")
    binary = b"".join(base64.b64decode(x["data"],validate=True) for x in chunks)
    if len(binary) != archive["size"] or hashlib.sha256(binary).hexdigest() != archive["sha256"]:
        raise ValueError("Archive integrity mismatch")
    return binary


def verify_new_graph(before, after, change, intent, actor):
    """Structural checks on trusted native result, not a second VAT engine."""
    doc = intent["document"]
    action = intent["op"]
    added = lambda t: [v for (k,_),v in change.items() if k==t and v is not None]
    if action == "post":
        return
    archive = one(added("issued_originals"))
    if archive["configuration"]!=PROFILE or archive["actor"]!=actor:
        raise ValueError("Invalid generated source identity")
    check_archive(after,archive)
    if set(x["original_id"] for x in added("issued_original_chunks"))!={archive["id"]}:
        raise ValueError("Unbound archive chunks")
    if action=="issue-original":
        if archive["document_id"]!=doc or archive["form_id"]!=3:
            raise ValueError("Wrong original issue identity")
        return
    # Native trusted engine already validates complete exact GL and country
    # admission. Independently compare identity, immutable source and net inverse.
    original=one([r for r in rows(before,"issued_originals") if r["document_id"]==doc])
    check_archive(before,original)
    reversal=one(added("documents"))
    link=one(added("reversal_links"))
    capture=one(added("posting_revisions"))
    if (reversal["correction_of"]!=doc or not reversal["posted"] or not reversal["exact_money"] or
        link["original_id"]!=doc or link["reversal_id"]!=reversal["id"] or
        link["revision_id"]!=original["posting_revision_id"] or capture["document_id"]!=reversal["id"] or
        archive["document_id"]!=reversal["id"] or archive["posting_revision_id"]!=capture["id"] or archive["form_id"]!=4):
        raise ValueError("Incomplete reversal archive graph")
    old=[r for r in rows(before,"entries") if r["document_id"]==doc]
    current=added("entries")
    old_capture=[r for r in rows(before,"revision_entries") if r["revision_id"]==link["revision_id"]]
    new_capture=added("revision_entries")
    def movement(r,inverse=False):
        a,b=("credit","debit") if inverse else ("debit","credit")
        return (r[a+"_id"],r[b+"_id"],r[a+"_subconto_id"],r[b+"_subconto_id"],r["amount_minor"],r["exact_money"])
    def same(a,b,inverse=False):return Counter(movement(r,inverse) for r in a)==Counter(movement(r)for r in b)
    if not old or not same(old,old_capture) or not same(old,current,True) or not same(current,new_capture):
        raise ValueError("Reversal/capture does not match preserved original")
    if any(r["document_id"]!=reversal["id"] for r in current) or any(r["revision_id"]!=capture["id"] for r in new_capture):
        raise ValueError("Unexpected reversal graph edge")


def publish(store, runner, account, name, revision, request_token, intent, *, trusted_today):
    """Test-only server intent API; no public Function dispatch calls this."""
    if type(intent) is not dict or intent.get("op") not in {"post","issue-original","cancel-unpaid"}:
        raise ValueError("Unsupported intent")
    kind=intent["op"];expected={"op","document"}
    if kind=="cancel-unpaid":expected|={"event","reason","confirmed"}
    if set(intent)!=expected:raise ValueError("Unexpected intent field")
    source_id=integer(intent["document"]);integer(revision);token(request_token)
    if kind=="cancel-unpaid" and (intent["confirmed"] is not True or not isinstance(intent["reason"],str) or
        not intent["reason"].strip() or len(intent["reason"].encode())>=256 or
        date.fromisoformat(intent["event"]).isoformat()!=intent["event"]):
        raise ValueError("Actual documented cancellation required")
    book=store.identity.find_book(account,name)
    if not book:raise KeyError("Private book missing")
    book,generation=store._book(account,book)
    fingerprint=digest(["trusted-native-v11-prototype",book,generation,revision,intent])
    if (receipt:=store._receipt(book,request_token)):
        return store._result(receipt,fingerprint,generation)
    head=store._head(book)
    if not head or head["revision"]!=revision:raise Conflict("Stale intent")
    meta,version,fields=store._meta(head)
    if version!=11 or sum(meta["counts"].values())>MAX_ROWS:raise ValueError("Only bounded current-v11 proof")
    # Store.open independently checks ownership, counts, order and exact head.
    opened=store.open(account,name)
    if opened["r"]!=revision or opened.get("b")!=book or "tables" not in opened:
        raise Conflict("Unconfirmed bounded current group")
    before={"root":opened["root"],"tables":{t:[x["v"]for x in values]for t,values in opened["tables"].items()}}
    document=one([r for r in rows(before,"documents") if r["id"]==source_id])
    if kind=="post" and (document.get("posted") or not document.get("exact_money") or document.get("doc_type_id")!=2):
        raise ValueError("Only exact ordinary sale drafts")
    if kind=="issue-original" and document["date"]!=trusted_today:raise ValueError("Issue date must be actual local date")
    if kind=="cancel-unpaid" and intent["event"]!=trusted_today:raise ValueError("Not today's actual local event")
    actor="appwrite:"+account["$id"]  # real dispatch must obtain verified JWT account.
    after=compute(runner,before,intent,actor)
    if after["root"]!=before["root"] or set(after["tables"])!=set(before["tables"]):
        raise ValueError("Root/version or table presence changed")
    new_tables={"post":{"entries","posting_revisions","revision_entries","revision_lines"},
                "issue-original":{"issued_originals","issued_original_chunks"},
                "cancel-unpaid":{"documents","entries","posting_revisions","revision_entries",
                                 "reversal_links","issued_originals","issued_original_chunks"}}[kind]
    ops=[];delta=[];old={};new={};seed=head["seed_key"]
    for table, old_rows in before["tables"].items():
        original={r["id"]:r for r in old_rows}
        result={r["id"]:r for r in after["tables"][table]}
        if list(original)!=[n for n in result if n in original] or not set(original)<=set(result):
            raise ValueError("Deletion/reorder not qualified")
        next_ord=max((r["o"]for r in opened["tables"][table]),default=0)
        for n,v in result.items():
            previous=original.get(n)
            if previous==v:continue
            key=(table,n)
            if previous is None:
                if table not in new_tables:raise ValueError("Unexpected generated table")
                next_ord+=1024;integer(next_ord)
                row={"book_key":book,"seed_key":seed,"ord":next_ord,**v}
                ops.append(("create","n_"+table,rid(["row",book,seed,table,n]),row))
                delta.append([table,n,"c",{"ord":next_ord,"after":v}])
                meta["counts"][table]+=1
            else:
                if kind!="post" or (table,n)!=("documents",source_id) and not (table=="doc_lines" and previous["document_id"]==source_id):
                    raise ValueError("Protected existing row changed")
                if set(previous)!=set(v):raise ValueError("Native field presence changed")
                patch={k:value for k,value in v.items() if previous[k]!=value}
                ops.append(("update","n_"+table,rid(["row",book,seed,table,n]),patch))
                delta.append([table,n,"u",{k:{"before":previous[k],"after":value}for k,value in patch.items()}])
            old[key]=previous;new[key]=v
    if not ops or len(ops)>MAX_DATA_OPS or len(canonical(delta))>MAX_BYTES:raise ValueError("Bounded atomic graph required")
    verify_new_graph(before,after,new,intent,actor)
    if kind=="post":store._validate_transition(book,seed,fields,old,new,version)
    record=store._revision_data(book,seed,revision+1,request_token,fingerprint,meta,{"intent":intent,"rows":delta},generation)
    ops.append(("create","n_revisions",rid(["revision",book,revision+1]),record))
    try:store.db.atomic(ops)
    except (Conflict,Unresolved,ConnectionError,TimeoutError):
        if (receipt:=store._receipt(book,request_token)):
            return store._result(receipt,fingerprint,generation)
        raise Conflict("Stale or unresolved native intent")
    return {"b":book,"r":revision+1}


def draft(runner):
    root=ET.parse(APP/"share/configurations/nz-2026/demo.xml").getroot()
    root.set("orion-version","11")
    root.find("counterparties/counterparty").set("vat_id","NZ-SYNTHETIC-B")
    root.find("documents").clear();root.find("doc_lines").clear()
    ET.SubElement(root.find("documents"),"document",id="1",doc_type_id="2",counterparty_id="1",
                  date="2027-01-08",supply_date="2027-01-08",tax_date="2027-01-08",due_date="2027-01-21",
                  supply_kind="nz_b2b_tsi",tax_scheme="ordinary",exact_money="1",posted="0")
    ET.SubElement(root.find("doc_lines"),"doc_line",id="1",document_id="1",item_id="1",quantity="10",price="125",
                  vat_rate_id="1",quantity_milli="10000",price_minor="12500")
    minimal=parse_native(ET.tostring(root,encoding="utf-8"))
    witness=compute(runner,minimal,{"op":"post","document":1},"appwrite:synthetic-a")
    # Synthetic full native defaults for a disposable seed; no real history.
    for t in ("entries","posting_revisions","revision_entries","revision_lines"):witness["tables"][t]=[]
    witness["tables"]["documents"][0]["posted"]=False
    return witness


def run(runner):
    snapshot=draft(runner);rest=FakeREST();db=Tables(rest,"ledger-normalized-test")
    store=Store(db,Registry(db),approved_seeds={digest(snapshot)})
    name="Synthetic trusted NZ v11";seed=store.seed(ACCOUNT,name,"synthetic-seed",snapshot)
    def call(rev,t,intent,today="2027-01-08",account=ACCOUNT):
        return publish(store,runner,account,name,rev,t,intent,trusted_today=today)
    def refuse(fn):
        before=deepcopy(rest.rows)
        try:fn()
        except (ValueError,Conflict,PermissionError,KeyError):pass
        else:raise AssertionError("Unexpected accepted intent")
        assert rest.rows==before,"Refusal wrote data"
    post={"op":"post","document":1}
    issue={"op":"issue-original","document":1}
    cancel={"op":"cancel-unpaid","document":1,"event":"2027-01-18","reason":"Synthetic documented full cancellation","confirmed":True}
    refuse(lambda:call(1,"forged",dict(post,entries=[{"id":999}])))
    refuse(lambda:call(1,"missing-original",cancel,"2027-01-18"))
    assert call(1,"post",post)["r"]==2
    refuse(lambda:call(2,"wrong-date",issue,"2027-01-09"))
    rest.partial_stage=True
    refuse(lambda:call(2,"partial-issue",issue))
    # Two distinct tokens racing the same source/head must not each issue
    # their own original. The store revision unique slot serializes publication.
    rest.barrier=threading.Barrier(2)
    def race(t):
        try:return call(2,t,issue)["r"]
        except Conflict:return "conflict"
    try:
        with ThreadPoolExecutor(max_workers=2) as pool:
            outcomes=list(pool.map(race,["issue-a","issue-b"]))
    finally:rest.barrier=None
    assert Counter(outcomes)==Counter([3,"conflict"]),outcomes
    first=store.open(ACCOUNT,name)
    orig=one([x["v"]for x in first["tables"]["issued_originals"]])
    original_bytes=check_archive({"tables":{t:[x["v"]for x in rr]for t,rr in first["tables"].items()}},orig)
    refuse(lambda:call(3,"wrong-event",cancel,"2027-01-19"))
    refuse(lambda:call(3,"intruder",cancel,"2027-01-18",dict(ACCOUNT,**{"$id":"synthetic-b","email":"b@example.invalid"})))
    rest.lost_commit=True
    assert call(3,"cancel",cancel,"2027-01-18")["r"]==4
    assert call(3,"cancel",cancel,"2027-01-19")["r"]==4  # exact receipt, no re-stage after midnight
    refuse(lambda:call(3,"cancel",dict(cancel,reason="Different"),"2027-01-18"))
    refuse(lambda:call(3,"stale-other-token",cancel,"2027-01-18"))
    refuse(lambda:call(4,"duplicate",dict(cancel,reason="Different"),"2027-01-18"))
    result=store.open(ACCOUNT,name);assert result["r"]==4
    final={"tables":{t:[x["v"]for x in rr]for t,rr in result["tables"].items()}}
    assert check_archive(final,orig)==original_bytes
    notes=rows(final,"issued_originals");assert len(notes)==2
    correction=one([a for a in notes if a["form_id"]==4])
    correction_bytes=check_archive(final,correction)
    assert b"1250.00" in correction_bytes and b"187.50" in correction_bytes and b"1437.50" in correction_bytes
    assert all(r["actor"]=="appwrite:synthetic-a" for r in notes)
    assert all(r["actor"]=="appwrite:synthetic-a" for r in rows(final,"posting_revisions"))
    tx=next(t for t in rest.txs.values() if t["status"]=="committed" and
            any(x["tableId"]=="n_reversal_links" for x in t["staged"]))
    print("Native trusted NZ: post r2, original r3, correction r4 after lost acknowledgement; exact immutable archived bytes, forged input and stale/other-owner refused.")
    print("Correction transaction:",len(tx["staged"]),"operations including receipt;",len(canonical(tx["staged"])),"encoded bytes")
    print("Synthetic source amounts NZD 1250.00 + 187.50 = 1437.50; no real provider.")


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument("--runner",required=True,type=Path)
    run(ap.parse_args().runner.resolve())
