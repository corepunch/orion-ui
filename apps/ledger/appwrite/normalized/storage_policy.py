"""Reviewed provider/profile eligibility, never a caller assertion.

NZ offshore storage requires IRD approval of the provider or taxpayer.
Checked 2026-12-26; no applicable approval verified for Ledger/Appwrite.
This gate does not assert that other profiles are commercially released.
"""
from datetime import date
from registry import PROFILES,REVIEWED_DEMO_PROFILES

FRANKFURT="https://fra.cloud.appwrite.io/v1"
# Policy revision records the reviewed deployment, effective date and status.
# Absence of a matching entry means unavailable, not implicitly approved.
NZ_STORAGE_POLICY={
    ("nz-2026","appwrite",FRANKFURT):{
        "effective_from":date(2026,12,26),
        "status":"approval_unverified",
    }
}

class StorageAuthorizationRequired(PermissionError):
    pass

def require_storage(profile, endpoint, demo=False, today=None):
    if profile not in PROFILES:raise PermissionError("Unknown storage profile")
    if demo:
        if profile not in REVIEWED_DEMO_PROFILES:raise PermissionError("Unreviewed demo profile")
        return
    if profile=="nz-2026":
        effective=today if today is not None else date.today()
        review=NZ_STORAGE_POLICY.get((profile,"appwrite",endpoint))
        if review is None or effective<review["effective_from"]:
            raise StorageAuthorizationRequired("NZ cloud record storage has no applicable reviewed policy")
        # No verified NZ-hosted or approved offshore path. A reviewed future
        # authorization must implement its own scope/effective dates and
        # taxpayer identity binding (if individual), never a client checkbox.
        raise StorageAuthorizationRequired("NZ cloud record storage authorization unverified")

def require_organization(profile,row):
    if row.get("country_code")!=profile[:2].upper():
        raise PermissionError("Organization country must match immutable book profile")
