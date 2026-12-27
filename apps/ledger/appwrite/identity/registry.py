"""Qualification-only server identity and owner-book lookup contract.

Inputs are metadata from JWT-only Account.get, *never* a caller-provided
account body or role. The injected backend has server-only access to the
registry tables. No deployment, network client, deletion or shared-book role
management is implemented here.
"""
from datetime import datetime
from hashlib import sha256
import json
import re
from secrets import token_hex
import unicodedata

ACCOUNTS = "account_generations"
BOOKS = "books"
_ID = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,35}\Z")
_DATE = re.compile(r"\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d{1,6})?(?:Z|\+00:00)\Z")
_KEY = re.compile(r"[0-9a-f]{32}\Z")
_DIGEST = re.compile(r"[0-9a-f]{64}\Z")
_ACTIONS = frozenset({"read", "export", "publish"})


class Conflict(Exception):
    """Backend confirmed unique-row/index conflict (not ambiguous transport)."""


def _hash(parts):
    return sha256(json.dumps(parts, ensure_ascii=False, separators=(",", ":")).encode()).hexdigest()


def verified_identity(account):
    if not isinstance(account, dict) or account.get("status") is not True:
        raise PermissionError("Account unavailable")
    uid, created = account.get("$id"), account.get("$createdAt")
    if not isinstance(uid, str) or not _ID.fullmatch(uid):
        raise PermissionError("Invalid verified account identity")
    if not isinstance(created, str) or not _DATE.fullmatch(created):
        raise PermissionError("Missing verified account generation metadata")
    try:
        stamp = datetime.fromisoformat(created.replace("Z", "+00:00"))
    except ValueError:
        raise PermissionError("Invalid verified account generation metadata") from None
    return uid, stamp.isoformat(timespec="microseconds")


def _key(value):
    if not isinstance(value, str) or not _KEY.fullmatch(value):
        raise PermissionError("Invalid private registry key")
    return value


def _name_hash(name):
    if not isinstance(name, str) or not name.strip() or len(name.encode()) > 512:
        raise ValueError("Invalid book name")
    return _hash(["book-name", unicodedata.normalize("NFC", name)])


# Reserved fixed book namespace for one disposable editable demo per principal.
# Ordinary books cannot claim it, even by guessing the display name or key.
DEMO_BOOK_NAME="__ledger_internal_reviewed_demo_v11"
DEMO_BOOK_HASH=_name_hash(DEMO_BOOK_NAME)


def is_demo_name(name):
    return _name_hash(name)==DEMO_BOOK_HASH

PROFILES=frozenset({"ru-2026","de-2026","gb-2026","ie-2026","nz-2026","mt-2026"})

REVIEWED_DEMO_PROFILES=frozenset({"ru-2026","de-2026"})

def profile_for_name(name,demo_profile=None):
    """The RPC name's canonical profile is validated, not inferred from a locale."""
    _name_hash(name)
    if is_demo_name(name):
        if demo_profile not in REVIEWED_DEMO_PROFILES:raise PermissionError("Reviewed demo profile required")
        return demo_profile
    profile,sep,label=name.partition(":")
    if profile not in PROFILES or not sep or not label.strip() or any(ord(c)<32 for c in label):
        raise ValueError("Exact canonical book profile required")
    return profile


def _private_row(row):
    if not isinstance(row, dict) or row.get("$permissions") != []:
        raise PermissionError("Unsafe private registry row")


class Registry:
    """Backend `get(table,id)->dict|None`, `create(table,id,data)->dict`,
    `list(table,filters,limit=2)->list`; `create` raises Conflict ONLY for a
    confirmed unique violation. All reads must be uncached. Row metadata
    includes `$id` and exactly empty `$permissions`; state is server-managed.

    This is owner-only. A production publication must also atomically fence
    against concurrent owner/book-state changes; authorizing here is not a
    replacement for that transaction. Never enable deletion with this helper
    alone. Account.get must be verified by the calling server independently.
    """
    def __init__(self, backend):
        self.backend = backend

    def _generation(self, account, create=False):
        uid, created = verified_identity(account)
        rid = _hash(["account-generation", uid, created])[:32]
        row = self.backend.get(ACCOUNTS, rid)
        if row is None and not create:
            return None
        if row is None:
            data = {"account_id":uid, "account_created_at":created,
                    "generation":token_hex(16), "state":"active"}
            try:
                row = self.backend.create(ACCOUNTS, rid, data)
            except Conflict:
                row = self.backend.get(ACCOUNTS, rid)
        _private_row(row)
        if (row.get("$id") != rid or row.get("account_id") != uid or
                row.get("account_created_at") != created or row.get("state") != "active"):
            raise PermissionError("Account generation unavailable")
        return _key(row.get("generation"))

    def register(self, account):
        return self._generation(account, create=True)

    @staticmethod
    def _book(row, book, owner, name_hash=None):
        _private_row(row)
        _key(book)
        if (row.get("$id") != book or row.get("owner_generation") != owner or
                row.get("state") != "active" or row.get("profile") not in PROFILES or not isinstance(row.get("name_hash"), str) or
                not _DIGEST.fullmatch(row["name_hash"]) or
                (name_hash is not None and row["name_hash"] != name_hash)):
            raise PermissionError("Book unavailable")
        return row

    def _find(self, owner, name_hash):
        rows = self.backend.list(BOOKS, {"owner_generation":owner, "name_hash":name_hash}, limit=2)
        if not isinstance(rows, list) or len(rows) > 1:
            raise PermissionError("Ambiguous private book identity")
        if not rows:
            return None
        row = rows[0]
        _private_row(row)
        return self._book(row, row.get("$id"), owner, name_hash)

    def find_book(self, account, name, demo_profile=None):
        owner, name_hash = self._generation(account), _name_hash(name)
        if owner is None:
            return None
        row = self._find(owner, name_hash)
        if row is not None and row["profile"]!=profile_for_name(name,demo_profile):raise PermissionError("Book profile mismatch")
        return row["$id"] if row is not None else None

    def create_book(self, account, name, demo_profile=None):
        profile=profile_for_name(name,demo_profile)
        owner, name_hash = self._generation(account), _name_hash(name)
        if owner is None:
            raise PermissionError("Account registration required")
        # Creation is explicit. An existing name is a conflict, not a silently
        # opened book. A caller can use find_book after an ambiguous response.
        if self._find(owner, name_hash) is not None:
            raise Conflict("Book already exists")
        book = token_hex(16)
        row = self.backend.create(BOOKS, book, {"owner_generation":owner,
                                               "name_hash":name_hash, "profile":profile, "state":"active"})
        if self._book(row, book, owner, name_hash)["profile"]!=profile:raise PermissionError("Book profile mismatch")
        return book

    def resolve_book(self, account, book_key, action):
        if not isinstance(action, str) or action not in _ACTIONS:
            raise PermissionError("Unsupported owner operation")
        book = _key(book_key)
        owner = self._generation(account)
        if owner is None:
            raise PermissionError("Account registration required")
        return self._book(self.backend.get(BOOKS, book), book, owner)
