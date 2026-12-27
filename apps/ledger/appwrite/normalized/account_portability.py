"""Read-only committed account-book RPCs; separately disabled preview capability.
No auth transport or mutable provider operations. Caller must independently
verify ordinary account/current session and the exact isolated capability.
"""
from hmac import compare_digest, new as hmac_new
from hashlib import sha256
import re
from store import canonical,integer,Conflict
from registry import BOOKS
from schema import current_cloud_root

LIST='account_export_list'
OPEN='account_export_open'
PAGE='account_export_page'
BOOK_PAGE=8
NATIVE_PAGE=24
MAX_BOOKS=32
MAX_LIST_PAGES=64
MAX_ROWS=100_000
MAX_BYTES=256*1024*1024
FORMAT='ledger-committed-account-v1'
KEY=re.compile(r'[0-9a-f]{32}\Z')
PROFILE=re.compile(r'[a-z]{2}-[0-9]{4}\Z')
HEX64=re.compile(r'[0-9a-f]{64}\Z')
CURSOR=re.compile(r'v1\.([0-9a-f]{32})\.([0-9a-f]{64})\Z')


def key(value):
    if not isinstance(value,str) or not KEY.fullmatch(value):raise PermissionError('Invalid opaque book key')
    return value


def profile_id(value):
    if not isinstance(value,str) or not PROFILE.fullmatch(value):raise ValueError('Invalid immutable profile')
    return value


def cursor_for(owner,book):
    # The generation is an existing random server-private key. No new
    # per-write/per-account cursor storage, secret, or caller generation claim.
    raw=canonical([FORMAT,'list-cursor',key(book)])
    signature=hmac_new(bytes.fromhex(key(owner)),raw,sha256).hexdigest()
    return 'v1.'+book+'.'+signature


def cursor_book(owner,value):
    if not isinstance(value,str):raise PermissionError('Invalid account export cursor')
    match=CURSOR.fullmatch(value)
    if not match or not compare_digest(value,cursor_for(owner,match.group(1))):
        raise PermissionError('Invalid scoped account export cursor')
    return match.group(1)


class Portability:
    def __init__(self,store,account):
        if store.demo_expires_at is not None:raise PermissionError('Demo export is unavailable')
        self.store,self.account,self.db,self.identity=store,account,store.db,store.identity

    def _owner(self):
        # Read-only: never register a generation on export or use a client ID.
        return self.identity._generation(self.account)

    def _still_owner(self,owner):
        if self._owner()!=owner:raise PermissionError('Account generation changed')

    def _book(self,b,owner):
        # Exact immutable profile/storage eligibility from the shared model;
        # no raw Registry-only bypass, no alternate legacy representation.
        book,actual,profile=self.store._book(self.account,key(b),'export')
        if actual!=owner or book!=b:raise PermissionError('Private book scope changed')
        return book,profile_id(profile)

    def list_page(self,after=None):
        owner=self._owner()
        if owner is None:
            if after is not None:raise PermissionError('No account export cursor')
            return {'books':[],'next':None}
        prior=None;physical_cursor=None
        if after is not None:
            physical_cursor=cursor_book(owner,after)
            self._book(physical_cursor,owner)
            # Validate an actual current owned row before provider cursor use.
            prior=self.identity.resolve_book(self.account,physical_cursor,'export')['name_hash']
        # Existing unique owner/name index gives deterministic immutable order.
        # Scope the provider query by owner generation, never a global scan.
        raw=self.db.page(BOOKS,{'owner_generation':owner},('name_hash','ASC'),BOOK_PAGE,physical_cursor)
        if type(raw) is not list or len(raw)>BOOK_PAGE:raise ValueError('Invalid membership page')
        out=[];seen=set()
        for row in raw:
            b=key(row.get('$id'));name_hash=row.get('name_hash')
            if (row.get('$permissions')!=[] or row.get('owner_generation')!=owner or b in seen or
                not isinstance(name_hash,str) or not HEX64.fullmatch(name_hash) or (prior is not None and name_hash<=prior)):
                raise PermissionError('Invalid scoped membership order')
            prior=name_hash;seen.add(b)
            book,profile=self._book(b,owner)
            head=self.store._head(book)
            if head is None:continue  # uncommitted seed, not a financial book
            # Verify immutable profile/root/current table envelope before
            # advertising the membership, but send only opaque ID/revision/profile.
            self.store._meta(head,profile)
            out.append({'b':book,'r':integer(head['revision']),'profile':profile})
        self._still_owner(owner)
        # Provider may return a short page; advance until an explicit empty
        # page rather than assume that len < limit means end. A cursor can
        # traverse uncommitted seed rows without listing them as books.
        return {'books':out,'next':cursor_for(owner,raw[-1]['$id']) if raw else None}

    def open(self,b,r):
        r=integer(r);owner=self._owner()
        if owner is None:raise PermissionError('Private generation unavailable')
        book,profile=self._book(b,owner);head=self.store._head(book)
        if head is None or head['revision']!=r:raise Conflict('Book changed; restart account export')
        meta,version,fields=self.store._meta(head,profile)
        if set(meta['counts'])!=set(fields) or current_cloud_root(meta['root'],self.store.schema)!=version:
            raise ValueError('Invalid complete book envelope')
        after=self.store._head(book)
        if after is None or after['$id']!=head['$id']:raise Conflict('Book changed during export open')
        self._still_owner(owner)
        return {'b':book,'r':r,'profile':profile,'root':meta['root'],'counts':meta['counts']}

    def page(self,b,r,t,after=None):
        owner=self._owner()
        if owner is None:raise PermissionError('Private generation unavailable')
        book,profile=self._book(b,owner)
        # Shared Store.page is the exact current revision fence; no custom
        # raw row scan or current-memory snapshot shortcut for portability.
        result=self.store.page(self.account,book,r,t,after)
        self._still_owner(owner)
        current=self._book(book,owner)
        if current!=(book,profile):raise Conflict('Book profile changed')
        return result


EXPORT_OPS=frozenset({LIST,OPEN,PAGE})

def export_dispatch(store,account,body):
    if type(body) is not dict:raise ValueError('Invalid account export RPC')
    service=Portability(store,account);op=body.get('o')
    if op==LIST and set(body) in ({'o'},{'o','after'}):return service.list_page(body.get('after'))
    if op==OPEN and set(body)=={'o','b','r'}:return service.open(body['b'],body['r'])
    if op==PAGE and set(body) in ({'o','b','r','t'},{'o','b','r','t','after'}):
        return service.page(body['b'],body['r'],body['t'],body.get('after'))
    raise ValueError('Unknown or malformed account export RPC')
