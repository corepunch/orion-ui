#!/usr/bin/env python3
"""Serialized owner-project demo expiry cleanup. Dry run by default."""
import argparse
import fcntl
import json
import os
import time
from urllib.parse import urlencode

from main import transport,OWNER_QA_ENDPOINT,OWNER_QA_PROJECT,OWNER_QA_DATABASE,R1_PREFIX
from rest import Tables,HTTPFailure
from public_demo import MAX_PUBLIC_DEMOS,SLOTS,slot_identity,verify_slot
from demo_cleanup import expired_demo_plan,clean_public_slot,CLEANUP_GRACE_SECONDS
from store import demo_expiry,canonical
from registry import ACCOUNTS, _hash, verified_identity

def verify_no_other_auth(request,uid):
    query=urlencode([("queries[]",canonical({"method":"equal","attribute":"userId","values":[uid]}).decode()),
                     ("queries[]",canonical({"method":"limit","values":[1]}).decode())])
    checks=[("/users/identities?"+query,"identities"),("/users/"+uid+"/passkeys","passkeys"),
            ("/users/"+uid+"/memberships","memberships")]
    for path,field in checks:
        result=request("GET",path,None)
        if type(result.get("total")) is not int or result["total"]!=0 or result.get(field)!=[]:return False
    result=request("GET","/users/"+uid+"/sessions",None)
    sessions=result.get("sessions")
    return (type(sessions) is list and type(result.get("total")) is int and result["total"]==len(sessions)
            and all(s.get("provider")=="anonymous" and s.get("userId")==uid for s in sessions))

def sweep(request,now,apply=False,*,r1=False):
    prefix=R1_PREFIX if r1 else ""
    legacy=Tables(request,OWNER_QA_DATABASE) if r1 else None
    def user_get(uid):
        try:return request("GET","/users/"+uid,None)
        except HTTPFailure as e:
            if e.status==404:return None
            raise
    def user_delete(path):
        try:request("DELETE",path,None)
        except HTTPFailure as e:
            if e.status!=404:raise
    stats={"active":0,"expired":0,"planned_rows":0,"cleaned":0}
    for i in range(MAX_PUBLIC_DEMOS):
        db=Tables(request,OWNER_QA_DATABASE,prefix=prefix)  # independent bounded page budget per slot
        sid=f"demo-{i}";row=db.get(SLOTS,sid)
        if row is None:continue
        account={"$id":row["account_id"],"$createdAt":row["account_created_at"],"status":True}
        uid,created=verified_identity(account);data=slot_identity(account,row.get("profile"),row.get("reviewed_digest"));verify_slot(row,data)
        if now<demo_expiry(created)+CLEANUP_GRACE_SECONDS:
            stats["active"]+=1;continue
        stats["expired"]+=1
        if legacy is not None and (legacy.get(ACCOUNTS,_hash(["account-generation",uid,created])[:32]) is not None
                or legacy.list(SLOTS,{"identity":data["identity"]},limit=1)):
            raise PermissionError("R1 demo identity also has legacy records; manual review required")
        plan=expired_demo_plan(db,account,{uid},now,data["profile"],partial=True)
        if not plan["delete_disposable_account"]:raise PermissionError("Ordinary book present")
        actual=user_get(uid)
        if actual is not None:
            if (verified_identity({**actual,"status":True})!=(uid,created) or actual.get("email")!=""
                or actual.get("phone")!="" or actual.get("password") or not verify_no_other_auth(request,uid)):
                raise PermissionError("Non-disposable or changed account; manual review required")
        stats["planned_rows"]+=len(plan["delete_rows"])+1
        if apply and clean_public_slot(db,sid,user_get,lambda u:user_delete("/users/"+u),
                lambda u:user_delete("/users/"+u+"/sessions"),now,
                lambda u:verify_no_other_auth(request,u)):stats["cleaned"]+=1
    return stats

def cli():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--apply-expired",action="store_true",help="delete verified expired public demo resources only")
    p.add_argument("--r1",action="store_true",help="limit cleanup to R1 public demo slots")
    p.add_argument("--lock-file",required=True,help="private persistent lock path shared by the single scheduled operator")
    args=p.parse_args()
    key=os.environ.get("LEDGER_DEMO_CLEANUP_API_KEY")
    if not key:raise SystemExit("Authorized dedicated cleanup API key required in environment")
    if os.environ.get("LEDGER_DEMO_CLEANUP_PROJECT")!=OWNER_QA_PROJECT:
        raise SystemExit("Exact owner demo project confirmation required")
    # Local single operator lock; do not schedule other cleanup workers on
    # different hosts. A dropped response leaves the slot occupied.
    fd=os.open(args.lock_file,os.O_CREAT|os.O_RDWR|os.O_NOFOLLOW,0o600)
    with os.fdopen(fd,"w") as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        deadline=time.monotonic()+300
        request=transport(OWNER_QA_ENDPOINT,OWNER_QA_PROJECT,{"X-Appwrite-Key":key},deadline)
        print(json.dumps(sweep(request,time.time(),args.apply_expired,r1=args.r1),sort_keys=True))

if __name__=="__main__":cli()
