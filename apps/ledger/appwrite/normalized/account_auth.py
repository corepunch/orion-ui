"""Independently verified ordinary session metadata; pure, no auth side effects."""
from datetime import datetime
from registry import verified_identity

RECENT_SECONDS=300

def timestamp(value):
    if not isinstance(value, str):
        raise PermissionError("Invalid verified session timestamp")
    try:
        parsed = datetime.fromisoformat(value.replace("Z", "+00:00"))
        if parsed.tzinfo is None:
            raise ValueError
        return parsed.timestamp()
    except (ValueError, OverflowError):
        raise PermissionError("Invalid verified session timestamp") from None


def direct_identity_metadata(value):
    # The actual ordinary JWT Account.get returns impersonatorUserId=null,
    # while the current session omits it. Only absence/null are qualified;
    # an empty string, false/zero, other types or any non-null ID are not.
    # The optional impersonator capability must be absent or boolean false.
    return (isinstance(value,dict) and value.get("impersonatorUserId") is None and
            value.get("impersonator",False) is False)


def regular_actor(account, session, now, recent=False):
    uid, created = verified_identity(account)
    # The provider's `impersonator` capability flag is not its active
    # impersonation marker. The latter is present only for acted-as users.
    if (not direct_identity_metadata(account) or not direct_identity_metadata(session) or type(account.get("mfa")) is not bool or
        not isinstance(account.get("email"), str) or not account["email"] or
        session.get("userId") != uid or session.get("current") is not True or session.get("provider") != "email" or
        not isinstance(session.get("factors"), list) or not isinstance(session.get("$id"), str) or not session["$id"]):
        raise PermissionError("Regular verified password session required")
    factors = session["factors"]
    # Only the standard, explicitly modeled password + email/phone/TOTP
    # factors qualify. Recovery/custom factor semantics require separate
    # live review, so do not equate any arbitrary second string with MFA.
    qualified = {"password", "email", "phone", "totp"}
    if (not all(isinstance(f,str) and f in qualified for f in factors) or
        len(set(factors)) != len(factors) or "password" not in factors or
        len(factors) != (2 if account["mfa"] else 1)):
        raise PermissionError("Unqualified authentication factor metadata")
    started = timestamp(session.get("$createdAt"))
    if not timestamp(created) <= started <= now < timestamp(session.get("expire")):
        raise PermissionError("Expired or invalid verified session")
    if recent and now-started > RECENT_SECONDS:
        raise PermissionError("Fresh sign-in required")
    if account["mfa"]:
        mfa = timestamp(session.get("mfaUpdatedAt"))
        if not started <= mfa <= now or (recent and now-mfa > RECENT_SECONDS):
            raise PermissionError("Fresh MFA required")
    return uid, created
