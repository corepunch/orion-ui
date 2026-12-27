"""Bounded public anonymous sandbox admission. No public admin privileges."""
import re
from registry import verified_identity,REVIEWED_DEMO_PROFILES
from store import Conflict,DemoThrottled,digest,demo_expiry,check_demo_expiry

MAX_PUBLIC_DEMOS=8
SLOTS="demo_slots"

def anonymous_account(account,session):
    uid,created=verified_identity(account)
    if (account.get("email")!="" or account.get("phone")!="" or
        not isinstance(session,dict) or session.get("provider")!="anonymous" or session.get("userId")!=uid):
        raise PermissionError("Verified anonymous session required")
    return uid,created

def slot_identity(account,profile,reviewed_digest):
    uid,created=verified_identity(account)
    if profile not in REVIEWED_DEMO_PROFILES or not isinstance(reviewed_digest,str) or not re.fullmatch(r"[a-f0-9]{64}",reviewed_digest):
        raise PermissionError("Invalid reviewed demo binding")
    # Identity stays unique per anonymous account even if configuration changes.
    return dict(identity=digest(["public-demo-v11",uid,created]),account_id=uid,account_created_at=created,profile=profile,reviewed_digest=reviewed_digest)

def verify_slot(row,data):
    if (not isinstance(row,dict) or row.get("$permissions")!=[] or
        row.get("$id") not in {f"demo-{i}" for i in range(MAX_PUBLIC_DEMOS)} or
        any(row.get(k)!=v for k,v in data.items())):
        raise PermissionError("Invalid public demo slot")
    return row

def admit(db,account,profile,reviewed_digest,create=False):
    """Fixed create-only slots, unique identity; no reuse until cleanup completes."""
    data=slot_identity(account,profile,reviewed_digest)
    check_demo_expiry(demo_expiry(data["account_created_at"]))
    def prior():
        rows=db.list(SLOTS,{"identity":data["identity"]},limit=2)
        if len(rows)>1:raise PermissionError("Duplicate demo admission")
        return verify_slot(rows[0],data) if rows else None
    row=prior()
    if row:return row
    if not create:raise PermissionError("Demo admission required")
    # Deterministic bounded IDs and unique identity constrain simultaneous
    # admissions, including disjoint concurrent requests and lost ACK.
    for i in range(MAX_PUBLIC_DEMOS):
        check_demo_expiry(demo_expiry(data["account_created_at"]))
        try:return verify_slot(db.create(SLOTS,f"demo-{i}",data),data)
        except Conflict:
            row=prior()
            if row:return row
    raise DemoThrottled("Public demo capacity temporarily full")
