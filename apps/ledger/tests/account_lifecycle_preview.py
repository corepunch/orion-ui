"""Undeployed account deletion request/fence qualification, synthetic only.

Uses the actual normalized Store/Registry and the same TablesDB transaction
wire format. The injected provider must be the local synthetic witness. No
shipping Function, real Auth call, destructive cleanup or credential storage.
"""
from datetime import datetime
from pathlib import Path
from hmac import compare_digest
from secrets import token_hex
import re
import sys
from urllib.parse import urlencode

APP = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(APP / "appwrite/normalized"))
from main import dispatch
from registry import ACCOUNTS, Registry, verified_identity, _hash, _private_row, _key
from rest import Tables, HTTPFailure
from store import Store, Conflict, Unresolved, digest, rid

RECEIPTS = "account_deletion_requests"
POLICY = "qa-retention-draft-v1"
PENDING = "deletion_pending"
# These are proposed qualification-only metadata: one mutable nonce per
# generation, one immutable request per deletion. No event/receipt per save.
INTENT = "request_account_deletion"
RECENT_SECONDS = 300
PREVIEW = "account_deletion_preview"


def account_binding(uid,created):
    # Opaque account-switch guard, not an auth token. Derived anew from the
    # independently verified provider creation identity on both requests;
    # no caller identity, secret or additional durable record is trusted.
    return digest([PREVIEW,uid,created,POLICY])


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


class FencedTables(Tables):
    def __init__(self, request, account):
        if getattr(request, "synthetic_only", False) is not True:
            raise PermissionError("Local qualification transport required")
        super().__init__(request, "ledger-normalized-test")
        self.uid, self.created = verified_identity(account)
        self.account_row_id = _hash(["account-generation", self.uid, self.created])[:32]

    def generation_row(self, transaction=None, active=True, missing=False):
        path = self._path(ACCOUNTS, self.account_row_id)
        try:
            row = self.request("GET", path + ("?" + urlencode({"transactionId":transaction}) if transaction else ""), None)
        except HTTPFailure as e:
            if e.status == 404:
                if missing:
                    return None
                raise PermissionError("Account generation unavailable") from None
            # Provider capability/transport failure is not an authorization
            # verdict; keep the mutation unconfirmed and roll back pending.
            raise Unresolved("Generation lookup unconfirmed") from None
        _private_row(row)
        if (row.get("$id") != self.account_row_id or row.get("account_id") != self.uid or
            row.get("account_created_at") != self.created or row.get("state") not in ("active", PENDING)):
            raise PermissionError("Account generation unavailable")
        _key(row.get("generation")); _key(row.get("mutation_nonce"))
        if active and row["state"] != "active":
            raise PermissionError("Account fenced")
        return row

    def create(self, table, row, data):
        if table == ACCOUNTS:
            # Bootstrap is the only direct create; the immutable provider
            # creation identity prevents reuse. A pending row is never purged.
            if (row != self.account_row_id or data.get("account_id") != self.uid or data.get("account_created_at") != self.created or
                data.get("state") != "active" or set(data) != {"account_id", "account_created_at", "generation", "state"}):
                raise PermissionError("Invalid generation bootstrap")
            _key(data.get("generation"))
            return super().create(table, row, {**data, "mutation_nonce":token_hex(16)})
        self.atomic([("create", table, row, data)])
        result = self.get(table, row)
        if result is None or any(result.get(k) != v for k,v in data.items()) or result.get("$permissions") != []:
            raise Unresolved("Fenced create not acknowledged")
        return result

    def bulk_create(self, table, rows):
        if not 1 <= len(rows) <= 50 or any(r.get("$permissions") != [] for r in rows):
            raise ValueError("Invalid bounded seed batch")
        self.atomic([("create", table, r["$id"], {k:v for k,v in r.items() if k not in ("$id", "$permissions")}) for r in rows])

    def delete(self, table, row):
        raise PermissionError("Destructive cleanup not implemented")

    def atomic(self, ops, expires_at=None):
        if expires_at is not None or any(t in (ACCOUNTS, RECEIPTS) for _,t,_,_ in ops):
            raise PermissionError("Fenced adapter is regular-account only")
        self._commit(ops)

    def _commit(self, ops):
        # Free provider cap 100: reserve one existing generation-row touch.
        if not 1 <= len(ops) <= 99:
            raise ValueError("Fenced transaction operation budget exceeded")
        before = self.generation_row()
        nonce = token_hex(16)
        touch = {"action":"update", "databaseId":self.database,"tableId":ACCOUNTS,
                 "rowId":self.account_row_id,"data":{"mutation_nonce":nonce}}
        operations = [touch]
        for action,t,row,data in ops:
            if action not in ("create", "update"):
                raise PermissionError("Destructive cleanup not implemented")
            operations.append({"action":action,"databaseId":self.database,"tableId":t,"rowId":row,
                               "data":{**data,"$permissions":[]} if action == "create" else data})
        try:
            tx = self.request("POST", "/tablesdb/transactions", {})
            txid = tx["$id"]
            if not isinstance(txid,str) or not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9._-]{0,35}",txid):
                raise ValueError("Invalid transaction ID")
        except (HTTPFailure, ConnectionError, TimeoutError, KeyError):
            raise Unresolved("Unable to create fenced transaction") from None
        path = "/tablesdb/transactions/" + txid
        try:
            # Stage touch alone then check the *transactional* view, not a
            # preflight read. Any fence committed before touching is visible;
            # any committed after touching conflicts at final commit.
            self.request("POST", path+"/operations", {"operations":[touch]})
            staged = self.generation_row(transaction=txid)
            if staged["generation"] != before["generation"] or staged["mutation_nonce"] != nonce:
                raise PermissionError("Unexpected transactional generation state")
            self.request("POST", path+"/operations", {"operations":operations[1:]})
            state = self.request("GET", path, None)
            if state.get("$id") != txid or state.get("status") != "pending" or state.get("operations") != len(operations):
                raise Unresolved("Fenced stage not confirmed")
        except PermissionError:
            self._rollback_pending(path); raise
        except (HTTPFailure, ConnectionError, TimeoutError, Unresolved):
            self._rollback_pending(path)
            raise Unresolved("Fenced stage not confirmed") from None
        try:
            result = self.request("PATCH", path, {"commit":True})
            if result.get("$id") != txid or result.get("status") != "committed":
                raise Unresolved("Fenced commit unconfirmed")
        except HTTPFailure as e:
            if e.status == 409:
                raise Conflict("Fenced generation changed") from None
            raise Unresolved("Fenced commit unconfirmed") from None
        except (ConnectionError, TimeoutError):
            # Never roll back unknown commit; resolve durable receipt.
            raise Unresolved("Fenced commit unconfirmed") from None

    def request_deletion(self, account, now, policy):
        if policy != POLICY:
            raise ValueError("Review current policy")
        row = self.generation_row(active=False, missing=True)
        if row is None:
            try:
                Registry(self).register(account)
            except PermissionError:
                # A competing no-book request may bootstrap the generation
                # then fence it before this registration resolves. The raw
                # identity validation below still requires our exact row.
                pass
            row = self.generation_row(active=False)
        gen = row["generation"]
        request_id = rid([INTENT,gen])
        fp = digest([INTENT,gen,policy])
        data = {"generation":gen,"policy_version":policy,"request_hash":fp,
                "requested_at":int(now),"state":"pending_review"}
        def resolve():
            existing = self.get(RECEIPTS, request_id)
            actual = self.generation_row(active=False)
            if existing is None:
                if actual["state"] != "active":
                    raise Unresolved("Fence without valid request")
                return None
            _private_row(existing)
            if (actual["generation"] != gen or actual["state"] != PENDING or existing.get("$id") != request_id or
                any(existing.get(k) != data[k] for k in ("generation","policy_version","request_hash","state")) or
                type(existing.get("requested_at")) is not int or existing["requested_at"] > now):
                raise Unresolved("Deletion receipt inconsistent")
            return {"request_id":request_id, "state":"pending_review", "policy_version":policy}
        existing = resolve()
        if existing:
            return existing
        try:
            self._commit([("create",RECEIPTS,request_id,data),
                          ("update",ACCOUNTS,self.account_row_id,{"state":PENDING})])
        except (Conflict, Unresolved, PermissionError):
            existing = resolve()
            if existing:
                return existing
            raise Conflict("No deletion receipt; reauthenticate and retry") from None
        result = resolve()
        if result is None:
            raise Unresolved("No deletion receipt; do not claim success")
        return result


class Endpoint:
    """One isolated authenticated RPC boundary. Auth input is injected
    JWT-only provider metadata and independent server account scope; body
    has no account identity/role/credentials.
    No deployment route references this module.
    """
    def __init__(self, provider, verify, clock, approved_seeds=()):
        self.provider,self.verify,self.clock,self.approved_seeds=provider,verify,clock,approved_seeds

    def handle(self, proof, body):
        if not isinstance(proof,str) or not proof or len(proof)>8192:
            return 401,{"error":"authentication_required"}
        if type(body) is not dict:
            return 400,{"error":"invalid_request"}
        try:
            account,session,scope = self.verify(proof)
            # Scope is an independent server gate (e.g. owner-internal demo
            # allowlist), never a property supplied in the request body.
            if scope != "regular_account":
                raise PermissionError("Demo or non-regular account")
            now = self.clock()
            deleting = body.get("o") == INTENT
            uid,created = regular_actor(account,session,now,recent=deleting)
            db = FencedTables(self.provider,account)
            binding = account_binding(uid,created)
            if body.get("o") == PREVIEW:
                if set(body) != {"o"}:
                    return 400,{"error":"invalid_request"}
                db.generation_row(active=False,missing=True)
                return 200,{"policy_version":POLICY,"account_binding":binding,"state":"preview_only"}
            if deleting:
                if set(body) != {"o","policy_version","account_binding","confirmed"} or body["confirmed"] is not True:
                    return 400,{"error":"explicit_confirmation_required"}
                if body["policy_version"] != POLICY:
                    return 409,{"error":"review_current_policy"}
                if not isinstance(body["account_binding"],str) or not re.fullmatch(r"[0-9a-f]{64}",body["account_binding"]) or not compare_digest(body["account_binding"],binding):
                    return 409,{"error":"account_changed_review_again"}
                return 202,db.request_deletion(account,now,body["policy_version"])
            store = Store(db,Registry(db),approved_seeds=self.approved_seeds,max_open_rows=1000)
            # Any in-flight read must still pass the ordinary generation gate
            # before its response is returned. Already returned data cannot be
            # remotely recalled; user export disclosure is explicit.
            db.generation_row(missing=True)
            out = dispatch(store,account,body)
            db.generation_row()
            return 200,{"result":out}
        except PermissionError:
            return 403,{"error":"permission_denied"}
        except KeyError:
            return 404,{"error":"private_record_unavailable"}
        except Conflict:
            return 409,{"error":"conflicting_operation"}
        except (ValueError,TypeError,AttributeError):
            return 400,{"error":"invalid_request"}
        except (Unresolved,HTTPFailure,ConnectionError,TimeoutError):
            return 503,{"error":"operation_unconfirmed"}
