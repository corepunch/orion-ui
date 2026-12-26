"""Undeployed committed-account portability qualification, synthetic only.

Uses the reviewed immutable profile-aware Store and owner Registry. No new
shipping RPC, local editable database, production credential or schema change.
"""
from hmac import compare_digest, new as hmac_new
from hashlib import sha256
from pathlib import Path
import base64
import re
import sys

APP=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(APP/'appwrite/normalized'))
from account_lifecycle_preview import regular_actor
from registry import BOOKS
from rest import HTTPFailure
from schema import schema_for,current_cloud_root,validate_row,load_schema
from store import canonical,digest,integer,Conflict,Unresolved
from storage_policy import require_organization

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


class PortabilityEndpoint:
    """Isolated injected auth and Store factory; no live dispatch/transport.

    The verifier is independently JWT/Account.get/current-session metadata and
    server scope in tests. No caller-supplied account/generation or demo role.
    """
    def __init__(self,store_factory,verify,clock):self.store_factory,self.verify,self.clock=store_factory,verify,clock
    def handle(self,proof,body):
        if not isinstance(proof,str) or not proof or len(proof)>8192:return 401,{'error':'authentication_required'}
        if type(body) is not dict:return 400,{'error':'invalid_request'}
        try:
            account,session,scope=self.verify(proof)
            if scope!='regular_account':raise PermissionError('No account export for demo or other role')
            regular_actor(account,session,self.clock())
            service=Portability(self.store_factory(account),account);op=body.get('o')
            if op==LIST and set(body) in ({'o'},{'o','after'}):return 200,{'result':service.list_page(body.get('after'))}
            if op==OPEN and set(body)=={'o','b','r'}:return 200,{'result':service.open(body['b'],body['r'])}
            if op==PAGE and set(body) in ({'o','b','r','t'},{'o','b','r','t','after'}):
                return 200,{'result':service.page(body['b'],body['r'],body['t'],body.get('after'))}
            return 400,{'error':'invalid_request'}
        except PermissionError:return 403,{'error':'permission_denied'}
        except Conflict:return 409,{'error':'stale_account_export'}
        except KeyError:return 404,{'error':'private_record_unavailable'}
        except (ValueError,TypeError,AttributeError):return 400,{'error':'invalid_request'}
        except (HTTPFailure,Unresolved,ConnectionError,TimeoutError):return 503,{'error':'operation_unconfirmed'}


# Client-side streaming closure. RPC returns the successful result only;
# transport/auth errors are passed as exceptions and abort the entire artifact.
def collect_membership(rpc):
    pages=0;after=None;seen_cursors=set();books=[];seen_books=set()
    while True:
        pages+=1
        if pages>MAX_LIST_PAGES:raise ValueError('Account membership exceeds export page bound')
        body={'o':LIST} if after is None else {'o':LIST,'after':after}
        result=rpc(body)
        if type(result) is not dict or set(result)!={'books','next'} or type(result['books']) is not list or len(result['books'])>BOOK_PAGE:
            raise ValueError('Invalid committed membership page')
        for book in result['books']:
            if type(book) is not dict or set(book)!={'b','r','profile'}:raise ValueError('Invalid minimal book metadata')
            b=key(book['b']);integer(book['r']);profile_id(book['profile'])
            if b in seen_books or len(books)>=MAX_BOOKS:raise ValueError('Duplicate or excessive committed books')
            seen_books.add(b);books.append(dict(book))
        after=result['next']
        if after is None:
            if result['books']:raise ValueError('Membership ended without explicit empty page')
            return books
        if not isinstance(after,str) or not CURSOR.fullmatch(after) or after in seen_cursors:raise ValueError('Invalid repeated cursor')
        seen_cursors.add(after)


ARCHIVES={
 'import_attachments':('import_attachment_chunks','attachment_id'),
 'issued_originals':('issued_original_chunks','original_id'),
 'supplier_originals':('supplier_original_chunks','original_id'),
}
CHUNK_PARENT={chunks:(parent,fk) for parent,(chunks,fk) in ARCHIVES.items()}


# The native supplier validator already qualified the original's posting and
# narrow source semantics before storage. Independently bind streamed source
# identity and captured display metadata to the retained bytes, without
# interpreting arbitrary UBL, entity expansion or accumulating the payload.
class SupplierIdentity:
    def __init__(self,metadata):
        from xml.parsers import expat
        self.parser=expat.ParserCreate(namespace_separator=' ')
        self.stack=[];self.current=None;self.value='';self.seen=set()
        base='urn:oasis:names:specification:ubl:schema:xsd:'
        def path(*names):
            namespaces={'I':'Invoice-2','A':'CommonAggregateComponents-2','B':'CommonBasicComponents-2'}
            return tuple(base+namespaces[n[0]]+' '+n[2:] for n in ('I:Invoice',)+names)
        self.expected={path('B:ID'):metadata['source_number'],path('B:IssueDate'):metadata['issue_date'],
                       path('B:DueDate'):metadata['due_date'],path('B:DocumentCurrencyCode'):'EUR',
                       path('A:InvoiceLine','A:Item','B:Name'):metadata['item_name']}
        for role,which in (('AccountingSupplierParty','supplier'),('AccountingCustomerParty','buyer')):
            self.expected[path('A:'+role,'A:Party','A:PartyTaxScheme','B:CompanyID')]=metadata[which+'_vat']
            self.expected[path('A:'+role,'A:Party','A:PartyLegalEntity','B:RegistrationName')]=metadata[which+'_name']
        self.root=path()[0]
        self.parser.StartElementHandler=self.start;self.parser.EndElementHandler=self.end
        self.parser.CharacterDataHandler=self.text
        def no_dtd(*_):raise ValueError('Supplier original DTD or external entity forbidden')
        self.parser.StartDoctypeDeclHandler=no_dtd;self.parser.ExternalEntityRefHandler=no_dtd
    def start(self,name,attrs):
        if self.current is not None or len(self.stack)>=32 or (not self.stack and name!=self.root):
            raise ValueError('Invalid supplier original identity structure')
        self.stack.append(name);path=tuple(self.stack)
        if path in self.expected:
            if path in self.seen:raise ValueError('Duplicate supplier source identity field')
            self.current=path;self.value=''
    def text(self,data):
        if self.current is not None:
            self.value+=data
            if len(self.value.encode())>1024:raise ValueError('Supplier source identity field too long')
    def end(self,name):
        path=tuple(self.stack)
        if self.current==path:
            if self.value!=self.expected[path]:raise ValueError('Supplier source bytes disagree with captured metadata')
            self.seen.add(path);self.current=None;self.value=''
        self.stack.pop()
    def feed(self,data,end=False):
        from xml.parsers.expat import ExpatError
        try:self.parser.Parse(data,end)
        except ExpatError as e:raise ValueError('Invalid supplier source XML')from e
        if end and self.seen!=set(self.expected):raise ValueError('Incomplete supplier source identity fields')


def nonempty(value):return isinstance(value,str) and bool(value.strip())

def same_post(doc,rev):
    return (doc and rev and doc.get('posted') is True and doc.get('exact_money') is True and
            rev.get('exact_money') is True and rev.get('lines_captured') is True and rev.get('action')=='post' and
            rev.get('document_id')==doc['id'] and all(k in doc and k in rev and doc[k]==rev[k]
                for k in ('doc_type_id','amount_minor','vat_minor','total_minor','number','date')))


class ArchiveWitness:
    """Bounded per-original digest and compact financial/source identity state."""
    def __init__(self,profile=None):
        self.profile=profile;self.parents={t:{} for t in ARCHIVES};self.documents={};self.revisions={};self.parties=set()
        self.revisions_by_doc={};self.links={};self.issued={};self.suppliers={};self.supplier_hashes=set();self.supplier_sources=set()
        self.entries={};self.revision_entries={};self.lines={};self.revision_lines={}
    def row(self,t,v):
        if t=='documents':
            self.documents[v['id']]={k:v[k] for k in ('id','posted','exact_money','doc_type_id','amount_minor','vat_minor','total_minor','number','date',
                'correction_of','counterparty_id','currency_id','import_source','supply_kind','tax_scheme','supply_date','tax_date','due_date') if k in v}
        elif t=='posting_revisions':
            self.revisions[v['id']]={k:v[k]for k in ('id','document_id','exact_money','lines_captured','action','doc_type_id','amount_minor','vat_minor','total_minor','number','date','counterparty_id')if k in v}
            self.revisions_by_doc.setdefault(v.get('document_id'),[]).append(v['id'])
        elif t=='counterparties':self.parties.add(v['id'])
        elif t=='reversal_links':self.links.setdefault(v.get('reversal_id'),[]).append((v.get('original_id'),v.get('revision_id')))
        elif t in ('entries','revision_entries'):
            group=self.entries if t=='entries' else self.revision_entries;fk='document_id' if t=='entries' else 'revision_id'
            group.setdefault(v.get(fk),[]).append({k:v[k]for k in ('debit_id','credit_id','credit_subconto_id','amount_minor',
                'exact_money','currency_id','source_inactive','source_currencies_set','amount','date')if k in v})
        elif t in ('doc_lines','revision_lines'):
            group=self.lines if t=='doc_lines' else self.revision_lines;fk='document_id' if t=='doc_lines' else 'revision_id'
            group.setdefault(v.get(fk),[]).append({k:v[k]for k in ('id','source_line_id','item_id','vat_rate_id','quantity_milli','price_minor',
                'amount_minor','vat_minor','total_minor')if k in v})
        if t in ARCHIVES:
            n=integer(v['id']);size=v.get('size');sha=v.get('sha256');parser=None
            reason=v.get('unavailable','') if t=='import_attachments' else ''
            if not isinstance(reason,str):raise ValueError('Invalid unavailable import metadata')
            unavailable=bool(reason)
            if type(size) is not int or size<0 or (not unavailable and (not isinstance(sha,str) or not HEX64.fullmatch(sha))):
                raise ValueError('Invalid original archive metadata')
            if n in self.parents[t]:raise ValueError('Duplicate archive identity')
            if t!='import_attachments':
                doc=self.documents.get(v.get('document_id'));rev=self.revisions.get(v.get('posting_revision_id'))
                if not 0<size<=1024*1024 or not same_post(doc,rev):raise ValueError('Invalid original posting identity')
                if t=='issued_originals':
                    if (doc['id'] in self.issued or v.get('configuration')!=self.profile or
                        type(v.get('form_id')) is not int or v['form_id']<=0 or
                        not all(nonempty(v.get(k))for k in ('form_name','filename','issued_utc','document_number','document_date')) or
                        not isinstance(v.get('template_sha256'),str) or not HEX64.fullmatch(v['template_sha256']) or
                        v['document_number']!=doc['number'] or v['document_date']!=doc['date']):
                        raise ValueError('Invalid issued archive metadata')
                    self.issued[doc['id']]=(v['posting_revision_id'],v['configuration'],doc.get('correction_of',0))
                else:
                    party=v.get('counterparty_id');source=(v.get('supplier_vat'),v.get('source_number'))
                    if (self.profile!='de-2026' or doc['id'] in self.suppliers or party not in self.parties or party!=doc.get('counterparty_id') or
                        self.revisions_by_doc.get(doc['id'])!=[rev['id']] or
                        not self.supplier_posting(doc,rev) or
                        doc['doc_type_id']!=16 or doc.get('currency_id',0) or doc.get('import_source','') or doc.get('correction_of',0) or
                        doc.get('supply_kind')!='de_consultancy' or doc.get('tax_scheme')!='ordinary' or
                        doc.get('supply_date')!=doc['date'] or doc.get('tax_date')!=doc['date'] or
                        any(type(doc.get(k))is not int or doc[k]<=0 for k in ('amount_minor','vat_minor','total_minor')) or
                        v.get('issue_date')!=doc['date'] or v.get('due_date')!=doc.get('due_date') or
                        not all(nonempty(v.get(k))for k in ('recorded_utc','source_number','supplier_vat','supplier_name','buyer_vat','buyer_name','item_name')) or
                        v['supplier_vat']==v['buyer_vat'] or sha in self.supplier_hashes or source in self.supplier_sources):
                        raise ValueError('Invalid supplier archive metadata')
                    self.suppliers[doc['id']]=n;self.supplier_hashes.add(sha);self.supplier_sources.add(source)
                    parser=dict(v) # instantiate parser only when first source chunk arrives
            elif not unavailable and size>8*1024*1024:raise ValueError('Import attachment exceeds native archive bound')
            self.parents[t][n]={'size':size,'sha':sha,'unavailable':unavailable,'bytes':0,'ordinal':0,'digest':sha256(),'parser':parser}
        elif t in CHUNK_PARENT:
            parent,fk=CHUNK_PARENT[t];state=self.parents[parent].get(v.get(fk))
            if not state or state['unavailable'] or type(v.get('ordinal')) is not int or v['ordinal']!=state['ordinal'] or not isinstance(v.get('data'),str):
                raise ValueError('Invalid or out-of-order original chunk')
            try:data=base64.b64decode(v['data'],validate=True)
            except (ValueError,TypeError) as e:raise ValueError('Invalid original base64')from e
            expected=min(1533,state['size']-state['bytes'])
            if expected<=0 or len(data)!=expected:raise ValueError('Incorrect archive chunk byte count')
            state['digest'].update(data);state['bytes']+=len(data);state['ordinal']+=1
            if state['parser'] is not None:
                if isinstance(state['parser'],dict):state['parser']=SupplierIdentity(state['parser'])
                complete=state['bytes']==state['size'];state['parser'].feed(data,end=complete)
                if complete:state['parser']=None # do not retain parser after complete source
    def supplier_posting(self,doc,rev):
        # Native revision header's counterparty_id is for bank operations and
        # legitimately zero here. Supplier party evidence lives in both exact
        # debit/credit posting pairs and their captured revision entries.
        for rows in (self.entries.get(doc['id'],[]),self.revision_entries.get(rev['id'],[])):
            if len(rows)!=2:return False
            expected={(30,doc['amount_minor']),(11,doc['vat_minor'])}
            actual=set()
            for row in rows:
                if (row.get('exact_money') is not True or row.get('currency_id',0) or row.get('source_inactive',False) or
                    row.get('source_currencies_set',False) or row.get('credit_id')!=12 or row.get('credit_subconto_id')!=doc.get('counterparty_id') or
                    row.get('date')!=doc['date'] or type(row.get('amount_minor')) is not int or row.get('amount')!=row['amount_minor']/100.0):return False
                actual.add((row.get('debit_id'),row['amount_minor']))
            if actual!=expected:return False
        live=self.lines.get(doc['id'],[]);captured=self.revision_lines.get(rev['id'],[])
        if len(live)!=1 or len(captured)!=1:return False
        a,b=live[0],captured[0]
        return (b.get('source_line_id')==a['id'] and a.get('vat_rate_id')==b.get('vat_rate_id')==1 and
                all(k in a and k in b and a[k]==b[k]for k in ('item_id','quantity_milli','price_minor','amount_minor','vat_minor','total_minor')) and
                all(a.get(k)==doc.get(k)for k in ('amount_minor','vat_minor','total_minor')))
    def finish(self):
        for doc,(_,profile,correction) in self.issued.items():
            if correction>0:
                source=self.issued.get(correction)
                if not source or source[1]!=profile or self.links.get(doc)!=[(correction,source[0])]:
                    raise ValueError('Invalid issued correction source identity')
        for t,rows in self.parents.items():
            for s in rows.values():
                if s['unavailable']:
                    if s['bytes'] or s['ordinal']:raise ValueError('Unavailable import contains chunks')
                elif s['bytes']!=s['size'] or s['digest'].hexdigest()!=s['sha']:
                    raise ValueError('Incomplete or changed retained archive')
                elif s['parser'] is not None:raise ValueError('Supplier source identity unconfirmed')
        return {t:len(rows)for t,rows in self.parents.items()}


def ordered_tables(fields):
    # Native relations first; each archive parent before its chunks. All
    # 41 present tables, including empty ones, receive an explicit marker.
    archives=set(ARCHIVES)|set(CHUNK_PARENT)
    return sorted(set(fields)-archives)+sorted(ARCHIVES)+sorted(CHUNK_PARENT)


def stream_committed_account(rpc,emit):
    """Generate bounded canonical NDJSON records. `emit(record, manifest)`
    writes only to a private chosen-destination staging file. It must not
    publish until this function returns successfully with the final manifest.
    """
    before=collect_membership(rpc);schema=load_schema();schema_hash=digest(schema)
    total_rows=0;total_bytes=0;summaries=[]
    def write(record,manifest=False,book_hash=None):
        nonlocal total_bytes
        raw=canonical(record)+b'\n';total_bytes+=len(raw)
        if total_bytes>MAX_BYTES:raise ValueError('Account export byte bound exceeded')
        if book_hash is not None:book_hash.update(raw)
        emit(raw,manifest)
    write({'type':'header','format':FORMAT,'scope':'committed_cloud_books_only','schema_sha256':schema_hash})
    for member in before:
        b,r,profile=member['b'],member['r'],member['profile'];meta=rpc({'o':OPEN,'b':b,'r':r})
        if type(meta) is not dict or set(meta)!={'b','r','profile','root','counts'} or any(meta[k]!=member[k] for k in ('b','r','profile')):
            raise Conflict('Membership changed before opening book')
        version=current_cloud_root(meta['root'],schema);fields=schema_for(version,schema);counts=meta['counts']
        if type(counts) is not dict or set(counts)!=set(fields) or any(type(n) is not int or n<0 for n in counts.values()):raise ValueError('Invalid complete native table counts')
        if counts['organizations']!=1:raise ValueError('Exactly one profile-bound organization required')
        if total_rows+sum(counts.values())>MAX_ROWS:raise ValueError('Account export row bound exceeded')
        witness=ArchiveWitness(profile);book_hash=sha256();book_rows=0
        write({'type':'book','b':b,'r':r,'profile':profile,'root':meta['root'],'counts':counts},book_hash=book_hash)
        for t in ordered_tables(fields):
            write({'type':'table','name':t,'count':counts[t]},book_hash=book_hash)
            after=None;seen=set();last=0;n=0
            # Every table, even zero-count metadata, gets an actual fenced
            # empty-page check. Export is a full audit, not a normal book load.
            while True:
                body={'o':PAGE,'b':b,'r':r,'t':t}
                if after is not None:body['after']=after
                response=rpc(body)
                if type(response) is not dict or set(response)!={'rows'} or type(response['rows']) is not list or len(response['rows'])>NATIVE_PAGE:
                    raise ValueError('Invalid native export page')
                if not response['rows']:break
                for item in response['rows']:
                    if type(item) is not dict or set(item)!={'o','v'} or type(item['v']) is not dict:raise ValueError('Invalid typed export row')
                    order=integer(item['o']);v=item['v'];validate_row(t,v,version,schema);ident=integer(v['id'])
                    if t=='organizations':require_organization(profile,v)
                    if ident in seen or order<=last or n>=counts[t]:raise ValueError('Duplicate, unordered or excess export row')
                    seen.add(ident);last=order;after=ident;n+=1;book_rows+=1;total_rows+=1
                    witness.row(t,v)
                    write({'type':'row','table':t,'order':order,'value':v},book_hash=book_hash)
            if n!=counts[t]:raise ValueError('Incomplete native table export')
        originals=witness.finish();summary={'b':b,'r':r,'profile':profile,'rows':book_rows,'sha256':book_hash.hexdigest(),'archives':originals}
        write({'type':'book_end',**summary});summaries.append(summary)
    after=collect_membership(rpc)
    if after!=before:raise Conflict('Committed membership or revision changed; discard account export')
    manifest={'type':'manifest','format':FORMAT,'scope':'committed_cloud_books_only','schema_sha256':schema_hash,
              'books':summaries,'rows':total_rows,'book_count':len(before)}
    write(manifest,manifest=True)
    return manifest


def export_selected_account(rpc,select_destination,native_writer,repository):
    """Explicit selection and native no-overwrite publication, never offline editing.

    This is an isolated client harness. The real platform-selected folder
    grant/account UI and transport wiring remain separate release gates.
    """
    import subprocess
    selected=select_destination()
    if selected is None:return None
    destination=Path(selected)
    if not destination.is_absolute():raise ValueError('Explicit absolute destination required')
    child=subprocess.Popen([str(Path(native_writer).resolve()),'--selected-account-export',str(destination)],
                           cwd=repository,stdin=subprocess.PIPE,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    hashed=sha256()
    def emit(raw,manifest):
        hashed.update(raw)
        child.stdin.write((b'M ' if manifest else b'D ')+raw)
    try:
        result=stream_committed_account(rpc,emit)
        child.stdin.write(b'C '+hashed.hexdigest().encode()+b'\n')
        child.stdin.close()
        status=child.wait(timeout=30)
        if status==4:raise Unresolved('Complete artifact may have been published; directory durability unconfirmed. Verify destination, never overwrite or automatically retry.')
        if status!=0:raise OSError('Native account artifact publication failed')
        return result
    except BaseException:
        # EOF without a commit frame causes the native writer to remove only
        # its staging file; never send a completion after validation failure.
        try:child.stdin.close()
        except (BrokenPipeError,OSError):pass
        try:child.wait(timeout=30)
        except subprocess.TimeoutExpired:
            child.kill();child.wait()
        raise
