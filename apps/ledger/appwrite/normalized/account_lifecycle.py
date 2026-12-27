"""Private account deletion intake and write fence for a lifecycle-enabled database."""
from hmac import compare_digest
import math
import re
from secrets import token_hex
from urllib.parse import urlencode

from account_auth import regular_actor
from registry import ACCOUNTS, Registry, _hash, _key, _private_row, verified_identity
from rest import HTTPFailure, Tables
from store import MAX_SEED_BATCH, Conflict, Unresolved, digest, rid

RECEIPTS = "account_deletion_requests"
PENDING = "deletion_pending"
PREVIEW = "account_deletion_preview"
INTENT = "request_account_deletion"
LIFECYCLE_OPS = frozenset({PREVIEW, INTENT})
MAX_FENCED_OPERATIONS = 99
_POLICY = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]{0,63}")
_ROW_ID = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]{0,35}")
_BINDING = re.compile(r"[0-9a-f]{64}")
_RESERVED = frozenset({ACCOUNTS, RECEIPTS})


class LifecycleTables(Tables):
    """Use for every regular-account writer sharing the lifecycle schema."""
    max_data_ops = MAX_FENCED_OPERATIONS - 1  # one operation for the revision receipt

    def __init__(self, request, database, account, *, prefix=""):
        super().__init__(request, database, prefix=prefix)
        self.uid, self.created = verified_identity(account)
        self.account_row_id = _hash(["account-generation", self.uid, self.created])[:32]

    def _checked_generation(self, row, require_active):
        _private_row(row)
        if (row.get("$id") != self.account_row_id or row.get("account_id") != self.uid
                or row.get("account_created_at") != self.created
                or row.get("state") not in ("active", PENDING)):
            raise PermissionError("Account generation unavailable")
        _key(row.get("generation"))
        if row.get("mutation_nonce") is not None or row["state"] == PENDING:
            _key(row.get("mutation_nonce"))
        if require_active and row["state"] != "active":
            raise PermissionError("Account fenced")
        return row

    def generation_row(self, require_active=True, allow_missing=False, transaction=None):
        path = self._path(ACCOUNTS, self.account_row_id)
        if transaction is not None:
            path += "?" + urlencode({"transactionId": transaction})
        try:
            row = self.request("GET", path, None)
        except HTTPFailure as error:
            if error.status == 404:
                if allow_missing and transaction is None:
                    return None
                if transaction is None:
                    raise PermissionError("Account generation unavailable") from None
            raise Unresolved("Account generation lookup unconfirmed") from None
        return self._checked_generation(row, require_active)

    def get(self, table, row):
        if table == ACCOUNTS:
            if row != self.account_row_id:
                raise PermissionError("Account generation unavailable")
            return self.generation_row(allow_missing=True)
        if table == RECEIPTS:
            raise PermissionError("Private deletion receipt")
        return super().get(table, row)

    def create(self, table, row, data):
        if table == ACCOUNTS:
            if (row != self.account_row_id or data.get("account_id") != self.uid
                    or data.get("account_created_at") != self.created or data.get("state") != "active"
                    or set(data) != {"account_id", "account_created_at", "generation", "state"}):
                raise PermissionError("Invalid account generation bootstrap")
            _key(data["generation"])
            return super().create(table, row, {**data, "mutation_nonce": token_hex(16)})
        self.atomic([("create", table, row, data)])
        result = self.get(table, row)
        if result is None:
            raise Unresolved("Fenced create not acknowledged")
        _private_row(result)
        if result.get("$id") != row or any(result.get(key) != value for key, value in data.items()):
            raise Unresolved("Fenced create not acknowledged")
        return result

    def bulk_create(self, table, rows):
        if not 1 <= len(rows) <= MAX_SEED_BATCH or any(row.get("$permissions") != [] for row in rows):
            raise ValueError("Invalid bounded seed batch")
        self.atomic([
            ("create", table, row["$id"], {key: value for key, value in row.items()
                                           if key not in ("$id", "$permissions")})
            for row in rows
        ])

    def delete(self, table, row):
        raise PermissionError("Direct row deletion is unavailable")

    def atomic(self, ops, expires_at=None):
        if expires_at is not None or any(table in _RESERVED for _, table, _, _ in ops):
            raise PermissionError("Regular-account business operations required")
        self._commit(ops)

    def _operation(self, action, table, row, data):
        table_id = self.table_id(table)
        if action not in ("create", "update", "delete") or not _ROW_ID.fullmatch(row):
            raise ValueError("Unsupported fenced row operation")
        entry = {"action": action, "databaseId": self.database, "tableId": table_id, "rowId": row}
        if action == "create":
            entry["data"] = {**data, "$permissions": []}
        elif action == "update":
            entry["data"] = data
        return entry

    def _commit(self, ops):
        if not 1 <= len(ops) <= MAX_FENCED_OPERATIONS:
            raise ValueError("Fenced transaction operation budget exceeded")
        before = self.generation_row()
        nonce = token_hex(16)
        touch = self._operation("update", ACCOUNTS, self.account_row_id, {"mutation_nonce": nonce})
        operations = [self._operation(*op) for op in ops]
        try:
            tx = self.request("POST", "/tablesdb/transactions", {})
            txid = tx.get("$id") if isinstance(tx, dict) else None
            if not isinstance(txid, str) or not _ROW_ID.fullmatch(txid):
                raise Unresolved("Invalid transaction identity")
        except (HTTPFailure, ConnectionError, TimeoutError):
            raise Unresolved("Unable to create fenced transaction") from None
        path = "/tablesdb/transactions/" + txid
        try:
            self.request("POST", path + "/operations", {"operations": [touch]})
            # A fence committed before this touch is visible in the staged row.
            # A competing update after the touch conflicts at commit.
            staged = self.generation_row(transaction=txid)
            if staged["generation"] != before["generation"] or staged["mutation_nonce"] != nonce:
                raise Unresolved("Transaction generation touch unconfirmed")
            self.request("POST", path + "/operations", {"operations": operations})
            state = self.request("GET", path, None)
            if (not isinstance(state, dict) or state.get("$id") != txid or state.get("status") != "pending"
                    or type(state.get("operations")) is not int or state["operations"] != len(operations) + 1):
                raise Unresolved("Fenced transaction stage unconfirmed")
        except (PermissionError, Unresolved):
            self._rollback_pending(path)
            raise
        except (HTTPFailure, ConnectionError, TimeoutError):
            self._rollback_pending(path)
            raise Unresolved("Fenced transaction stage unconfirmed") from None
        try:
            result = self.request("PATCH", path, {"commit": True})
            if not isinstance(result, dict) or result.get("$id") != txid or result.get("status") != "committed":
                raise Unresolved("Fenced commit unconfirmed")
        except HTTPFailure as error:
            if error.status == 409:
                raise Conflict("Fenced generation changed") from None
            raise Unresolved("Fenced commit unconfirmed") from None
        except (ConnectionError, TimeoutError):
            raise Unresolved("Fenced commit unconfirmed") from None

    def _receipt(self, generation):
        request_id = rid([INTENT, generation])
        existing = super().get(RECEIPTS, request_id)
        actual = self.generation_row(require_active=False)
        if actual["generation"] != generation:
            raise Unresolved("Account generation changed")
        if existing is None and actual["state"] == "active":
            return None
        if existing is None:
            # Account fence may have committed between the two independent reads.
            existing = super().get(RECEIPTS, request_id)
        if not isinstance(existing, dict) or existing.get("$permissions") != []:
            raise Unresolved("Deletion receipt unavailable")
        policy = existing.get("policy_version")
        requested_at = existing.get("requested_at")
        if (actual["state"] != PENDING or existing.get("$id") != request_id
                or existing.get("generation") != generation or existing.get("state") != "pending_review"
                or not isinstance(policy, str) or not _POLICY.fullmatch(policy)
                or existing.get("request_hash") != digest([INTENT, generation, policy])
                or type(requested_at) is not int or requested_at <= 0):
            raise Unresolved("Deletion receipt does not match the account fence")
        return {"request_id": request_id, "state": "pending_review", "policy_version": policy}

    def _request_deletion(self, account, now, policy):
        row = self.generation_row(require_active=False, allow_missing=True)
        if row is None:
            try:
                Registry(self).register(account)
            except PermissionError:
                # A concurrent request can fence the new generation before
                # registration resolves. The exact private row is checked next.
                pass
            row = self.generation_row(require_active=False)
        generation = row["generation"]
        existing = self._receipt(generation)
        if existing is not None:
            return existing
        data = {"generation": generation, "policy_version": policy, "requested_at": int(now),
                "state": "pending_review", "request_hash": digest([INTENT, generation, policy])}
        try:
            self._commit([
                ("create", RECEIPTS, rid([INTENT, generation]), data),
                ("update", ACCOUNTS, self.account_row_id, {"state": PENDING}),
            ])
        except (Conflict, Unresolved, PermissionError):
            existing = self._receipt(generation)
            if existing is not None:
                return existing
            raise
        result = self._receipt(generation)
        if result is None:
            raise Unresolved("Deletion receipt unavailable")
        return result


def lifecycle_dispatch(db, account, session, body, policy_version, now):
    """Dispatch only after the caller authenticates the regular-account scope."""
    if not isinstance(policy_version, str) or not _POLICY.fullmatch(policy_version):
        raise Unresolved("Invalid lifecycle policy configuration")
    if type(now) not in (int, float) or not math.isfinite(now) or now < 1:
        raise Unresolved("Invalid lifecycle clock")
    if type(body) is not dict:
        raise ValueError("Invalid lifecycle request")
    op = body.get("o")
    if not isinstance(op, str) or op not in LIFECYCLE_OPS:
        raise ValueError("Unknown lifecycle operation")
    uid, created = regular_actor(account, session, now, recent=op == INTENT)
    if (uid, created) != (db.uid, db.created):
        raise PermissionError("Account generation unavailable")
    binding = digest([PREVIEW, uid, created, policy_version])
    if op == PREVIEW:
        if set(body) != {"o"}:
            raise ValueError("Invalid deletion preview")
        row = db.generation_row(require_active=False, allow_missing=True)
        if row is not None and row["state"] == PENDING:
            return 200, db._receipt(row["generation"])
        return 200, {"policy_version": policy_version, "account_binding": binding, "state": "confirmation_required"}
    if set(body) != {"o", "policy_version", "account_binding", "confirmed"} or body["confirmed"] is not True:
        return 400, {"error": "explicit_confirmation_required"}
    if body["policy_version"] != policy_version:
        return 409, {"error": "review_current_policy"}
    submitted = body["account_binding"]
    if not isinstance(submitted, str) or not _BINDING.fullmatch(submitted) or not compare_digest(submitted, binding):
        return 409, {"error": "account_changed_review_again"}
    return 202, db._request_deletion(account, now, policy_version)
