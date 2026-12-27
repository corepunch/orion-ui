"""Operator-only cleanup of exact disposable demo namespaces.

Never packaged in or accessible from the public Function. Run one serialized
worker; slot reuse is permitted only after the expiry/grace, complete cleanup,
and exact disposable account/session handling. Dry QA inventory remains available.
"""
import re
import json
from registry import Registry,verified_identity,DEMO_BOOK_NAME,DEMO_BOOK_HASH,_hash,REVIEWED_DEMO_PROFILES
from schema import schema_for,load_schema
from store import demo_expiry,rid,DEMO_MAX_ROWS,DEMO_MAX_REVISIONS,native_data,integer

# A pending Appwrite transaction defaults to 300 seconds; allow the server's
# maximum execution deadline and extra margin before enumerating private rows.
CLEANUP_GRACE_SECONDS=360


def expired_demo_plan(db,account,approved_demo_ids,now,profile,partial=False):
    if profile not in REVIEWED_DEMO_PROFILES:raise PermissionError("Unreviewed cleanup profile")
    uid,created=verified_identity(account)
    if uid not in approved_demo_ids or now<demo_expiry(created)+CLEANUP_GRACE_SECONDS:
        raise PermissionError("Disposable demo cleanup is not yet authorized")
    identity=Registry(db);generation=identity._generation(account)
    if generation is None:
        return {"revoke_sessions_for":uid,"delete_rows":[],"delete_disposable_account":True}
    book=identity.find_book(account,DEMO_BOOK_NAME,profile)
    books=db.all("books",{"owner_generation":generation})
    for row in books:
        identity._book(row,row["$id"],generation)
    if book is None:
        if books:raise PermissionError("Account owns non-demo books")
        return {"revoke_sessions_for":uid,"delete_rows":[["account_generations",_hash(["account-generation",uid,created])[:32]]],
                "delete_disposable_account":True}
    record=identity.resolve_book(account,book,"read")
    if record.get("name_hash")!=DEMO_BOOK_HASH or record.get("profile")!=profile:raise PermissionError("Not a demo book")
    # One immutable seed intent covers both staged-unpublished and committed
    # typed rows. Never enumerate a different prior generation or account.
    intent_id=rid(["seed-intent",book]);intent=db.get("n_seed_intents",intent_id)
    revisions=db.all("n_revisions",{"book_key":book},("revision","ASC"))
    if intent is None and revisions:raise ValueError("Missing demo seed intent")
    plan=[]
    if intent is not None:
        seed=intent.get("seed_key")
        if (intent.get("$permissions")!=[] or intent.get("$id")!=intent_id or
            intent.get("book_key")!=book or intent.get("actor_generation")!=generation or
            not isinstance(seed,str) or not re.fullmatch(r"[a-f0-9]{64}",seed)):
            raise PermissionError("Invalid demo seed namespace")
        schema=load_schema();fields=schema_for(schema["version"],schema)
        for t,meta in fields.items():
            rows=db.all("n_"+t,{"book_key":book,"seed_key":seed})
            for row in rows:
                native=native_data(row,meta);n=integer(native["id"])
                if (row.get("$permissions")!=[] or row.get("book_key")!=book or
                    row.get("seed_key")!=seed or row.get("$id")!=rid(["row",book,seed,t,n])):
                    raise PermissionError("Invalid demo resource identity")
                plan.append(["n_"+t,row["$id"]])
                if len(plan)>DEMO_MAX_ROWS:raise ValueError("Demo row bound exceeded")
        if len(revisions)>DEMO_MAX_REVISIONS:raise ValueError("Demo revision bound exceeded")
        for n,row in enumerate(revisions,1):
            revision=integer(row["revision"])
            if partial:n=revision
            if (row.get("$permissions")!=[] or row.get("book_key")!=book or
                row.get("seed_key")!=seed or row.get("actor_generation")!=generation or
                not 1<=revision<=DEMO_MAX_REVISIONS or revision!=n or row.get("$id")!=rid(["revision",book,n]) or json.loads(row["root"]).get("profile")!=profile):
                raise PermissionError("Invalid demo revision identity")
            plan.append(["n_revisions",row["$id"]])
        plan.append(["n_seed_intents",intent_id])
    plan.append(["books",book])
    sole=len(books)==1 and books[0]["$id"]==book
    if sole:plan.append(["account_generations",_hash(["account-generation",uid,created])[:32]])
    return {"revoke_sessions_for":uid,"delete_rows":plan,"delete_disposable_account":sole}

def clean_public_slot(db,slot_id,user_get,user_delete,user_revoke,now,is_disposable=None):
    """Privileged operator ONLY, never an app RPC. Slots released last.

    The caller must supply independently authorized exact owner project admin
    operations. A partial failure preserves slot/intent so the next run
    resumes without exposing partial data. No converted or reused account ID
    is deleted. Wait for all prior admitted transactions to expire first.
    """
    from public_demo import MAX_PUBLIC_DEMOS,SLOTS,slot_identity,verify_slot
    if slot_id not in {f"demo-{i}" for i in range(MAX_PUBLIC_DEMOS)}:
        raise PermissionError("Invalid public slot")
    row=db.get(SLOTS,slot_id)
    if row is None:return False
    account={"$id":row["account_id"],"$createdAt":row["account_created_at"],"status":True}
    uid,created=verified_identity(account)
    data=slot_identity(account,row.get("profile"),row.get("reviewed_digest"));verify_slot(row,data)
    if now<demo_expiry(created)+CLEANUP_GRACE_SECONDS:return False
    actual=user_get(uid)
    # User may have converted or reused ID: never revoke/delete a different
    # or registered account. Cleanup the exact expired book generation only.
    def only_guest(actual):
        return actual.get("email")=="" and actual.get("phone")=="" and not actual.get("password") and (is_disposable is None or is_disposable(uid))
    disposable=False
    if actual is not None:
        verified={**actual,"status":True}
        disposable=(verified_identity(verified)==(uid,created) and only_guest(actual))
    if actual is not None and not disposable:
        raise PermissionError("Non-disposable or changed account; manual review required")
    plan=expired_demo_plan(db,account,{uid},now,data["profile"],partial=True)
    if not plan["delete_disposable_account"]:
        raise PermissionError("Account owns ordinary books; manual review required")
    if disposable:user_revoke(uid)
    for table,rid_value in plan["delete_rows"]:db.delete(table,rid_value)
    if disposable:
        # Verify again after deleting rows, not blindly delete reused identity.
        actual=user_get(uid)
        if actual is not None:
            if verified_identity({**actual,"status":True})!=(uid,created) or not only_guest(actual):
                raise PermissionError("Account changed during cleanup; manual review required")
            user_delete(uid)
    # A single serialized cleanup worker is required. Recheck exact slot
    # identity immediately before freeing, never delete an unexpected row.
    verify_slot(db.get(SLOTS,slot_id),data)
    db.delete(SLOTS,slot_id)
    return True
