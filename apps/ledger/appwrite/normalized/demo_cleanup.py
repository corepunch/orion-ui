"""Read-only operator cleanup plan for explicitly approved expired QA demo users.

Not packaged in the Function and deliberately no live command or delete API.
The operator must revoke the disposable account's sessions/execute ACL, wait
the bounded grace period, then independently authorize exact resource deletes.
Public guest launch is not qualified by this dry planning helper.
"""
import re
from registry import Registry,verified_identity,DEMO_BOOK_NAME,DEMO_BOOK_HASH,_hash
from schema import schema_for,load_schema
from store import demo_expiry,rid,DEMO_MAX_ROWS,DEMO_MAX_REVISIONS,native_data,integer

# A pending Appwrite transaction defaults to 300 seconds; allow the server's
# maximum execution deadline and extra margin before enumerating private rows.
CLEANUP_GRACE_SECONDS=360


def expired_demo_plan(db,account,approved_demo_ids,now):
    uid,created=verified_identity(account)
    if uid not in approved_demo_ids or now<demo_expiry(created)+CLEANUP_GRACE_SECONDS:
        raise PermissionError("Disposable demo cleanup is not yet authorized")
    identity=Registry(db);generation=identity._generation(account)
    if generation is None:
        return {"revoke_sessions_for":uid,"delete_rows":[],"delete_disposable_account":True}
    book=identity.find_book(account,DEMO_BOOK_NAME)
    books=db.all("books",{"owner_generation":generation})
    for row in books:
        identity._book(row,row["$id"],generation)
    if book is None:
        if books:raise PermissionError("Account owns non-demo books")
        return {"revoke_sessions_for":uid,"delete_rows":[["account_generations",_hash(["account-generation",uid,created])[:32]]],
                "delete_disposable_account":True}
    record=identity.resolve_book(account,book,"read")
    if record.get("name_hash")!=DEMO_BOOK_HASH:raise PermissionError("Not a demo book")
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
            if (row.get("$permissions")!=[] or row.get("book_key")!=book or
                row.get("seed_key")!=seed or row.get("actor_generation")!=generation or
                integer(row["revision"])!=n or row.get("$id")!=rid(["revision",book,n])):
                raise PermissionError("Invalid demo revision identity")
            plan.append(["n_revisions",row["$id"]])
        plan.append(["n_seed_intents",intent_id])
    plan.append(["books",book])
    sole=len(books)==1 and books[0]["$id"]==book
    if sole:plan.append(["account_generations",_hash(["account-generation",uid,created])[:32]])
    return {"revoke_sessions_for":uid,"delete_rows":plan,"delete_disposable_account":sole}
