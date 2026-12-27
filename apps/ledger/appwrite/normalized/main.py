"""Fresh normalized V5 Appwrite Function, disabled/unprovisioned by default."""
import hashlib
import json
import os
import re
import sys
import time
from http.client import HTTPException
from pathlib import Path
from urllib.request import Request,build_opener,HTTPRedirectHandler
from urllib.error import HTTPError,URLError

# Appwrite's Python entrypoint loader may execute this file without adding
# the deployment directory to sys.path. Resolve bundled sibling modules from
# the entrypoint itself, not the process cwd or a caller-provided path.
sys.path.insert(0,str(Path(__file__).resolve().parent))

from store import Store,Conflict,Unresolved,DemoThrottled,demo_expiry,check_demo_expiry,canonical,digest
from storage_policy import StorageAuthorizationRequired
from rest import Tables,HTTPFailure
from registry import Registry,verified_identity,DEMO_BOOK_NAME,REVIEWED_DEMO_PROFILES
from storage_policy import require_organization
from schema import current_cloud_root,schema_for
from public_demo import admit,anonymous_account
from account_auth import regular_actor
from account_portability import EXPORT_OPS,export_dispatch
from account_lifecycle import LIFECYCLE_OPS,LifecycleTables,lifecycle_dispatch


def strict_loads(raw):
    def pairs(items):
        result={}
        for k,v in items:
            if k in result:raise ValueError("Duplicate JSON field")
            result[k]=v
        return result
    def constant(_):raise ValueError("Nonfinite JSON number")
    return json.loads(raw,object_pairs_hook=pairs,parse_constant=constant)


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self,*args,**kwargs):return None


def transport(endpoint,project,authorization,deadline):
    if not re.fullmatch(r"https://[a-z0-9-]+\.cloud\.appwrite\.io/v1",endpoint):
        raise ValueError("Qualified Appwrite HTTPS endpoint required")
    opener=build_opener(NoRedirect())
    headers={"X-Appwrite-Project":project,"Content-Type":"application/json","Accept":"application/json",**authorization}
    def request(method,path,body):
        if not path.startswith("/") or "\r" in path or "\n" in path:raise ValueError("Invalid request path")
        payload=canonical(body) if body is not None else None
        if payload and len(payload)>2*1024*1024:raise ValueError("Provider request too large")
        remaining=deadline-time.monotonic()
        if remaining<=0:raise TimeoutError("Provider execution budget exceeded")
        try:
            with opener.open(Request(endpoint+path,data=payload,headers=headers,method=method),timeout=min(6,remaining)) as response:
                raw=response.read(2*1024*1024+1)
                if method=="DELETE" and response.status==204 and not raw:return {}
                if len(raw)>2*1024*1024:raise ConnectionError("Provider response too large")
                try: result=strict_loads(raw)
                except (ValueError,UnicodeDecodeError):raise ConnectionError("Unconfirmed provider response") from None
                if not isinstance(result,dict):raise ConnectionError("Unconfirmed provider response")
                return result
        except HTTPError as e:raise HTTPFailure(e.code)from None
        except (URLError,TimeoutError,HTTPException,ConnectionError):raise ConnectionError("Provider unavailable")from None
    return request


def reviewed_example(store,config):
    selected=store.demo_profile or os.getenv("LEDGER_V5_REVIEWED_EXAMPLE_CONFIG","")
    if config not in REVIEWED_DEMO_PROFILES or selected!=config:
        raise KeyError("Reviewed cloud example unavailable")
    path=Path(__file__).with_name("reviewed-example.json")
    if not path.is_file() or path.stat().st_size>1024*1024:raise KeyError("Reviewed cloud example unavailable")
    snapshot=strict_loads(path.read_text(encoding="utf-8"))
    if digest(snapshot) not in store.approved_seeds:raise KeyError("Reviewed cloud example unavailable")
    version=current_cloud_root(snapshot["root"],store.schema)
    if set(snapshot["tables"])!=set(schema_for(version,store.schema)) or len(snapshot["tables"]["organizations"])!=1:raise KeyError("Reviewed cloud example unavailable")
    require_organization(config,snapshot["tables"]["organizations"][0])
    return snapshot


def demo_dispatch(store,account,body,snapshot):
    """Only one reviewed editable synthetic sandbox; no arbitrary user names."""
    if type(body) is not dict:raise ValueError("Invalid demo RPC")
    op=body.get("o")
    if op=="demo_open" and set(body)=={"o","config"}:
        if body["config"]!=store.demo_profile:raise KeyError("Reviewed cloud example unavailable")
        uid,created=verified_identity(account)
        seed_token=digest(["reviewed-demo-v11",uid,created,store.demo_profile,digest(snapshot)])
        # Exact deterministic token resumes only the approved initial demo.
        # If already published, seed returns its immutable receipt; open the
        # latest current revision rather than create a new sandbox.
        store.seed(account,DEMO_BOOK_NAME,seed_token,snapshot)
        return store.open(account,DEMO_BOOK_NAME)
    if op=="demo_page" and set(body) in ({"o","b","r","t"},{"o","b","r","t","after"}):
        return store.page(account,body["b"],body["r"],body["t"],body.get("after"))
    if op=="demo_save" and {"o","b","r","t","p"}<=set(body)<={"o","b","r","t","p","h"}:
        return store.save(account,body["b"],body["r"],body["t"],body["p"],body.get("h"))
    raise PermissionError("Demo operation unavailable")


def dispatch(store,account,body):
    """Compact authenticated envelope: operation + only requested fields."""
    if type(body) is not dict:raise ValueError("Invalid RPC")
    op=body.get("o")
    if op=="open" and set(body)=={"o","name"}:return store.open(account,body["name"])
    if op=="page" and set(body) in ({"o","b","r","t"},{"o","b","r","t","after"}):
        return store.page(account,body["b"],body["r"],body["t"],body.get("after"))
    if op=="seed" and set(body)=={"o","name","t","snapshot"}:
        return store.seed(account,body["name"],body["t"],body["snapshot"])
    if op=="example" and set(body)=={"o","name","t","config"}:
        config=body["config"]
        if not isinstance(body["name"],str) or not isinstance(config,str) or not body["name"].startswith(config+":"):
            raise KeyError("Reviewed cloud example unavailable")
        return store.seed(account,body["name"],body["t"],reviewed_example(store,config))
    if op=="save" and {"o","b","r","t","p"}<=set(body)<={"o","b","r","t","p","h"}:
        return store.save(account,body["b"],body["r"],body["t"],body["p"],body.get("h"))
    raise ValueError("Unknown or malformed RPC")


# Public owner project identity, never an API key. The owner-internal QA
# gate cannot accidentally select a different project, region or database.
OWNER_QA_ENDPOINT="https://fra.cloud.appwrite.io/v1"
OWNER_QA_PROJECT="6b2eb951002b271cdaaa"
OWNER_QA_DATABASE="ledger-normalized-v5"
R1_PREFIX="r1_"
R1_POLICY="synthetic-r1"


def release_target(env):
    """A packaged R1 deployment is bound to one role and never reads legacy rows.

    The manifest travels with the code so activating or reverting an Appwrite
    deployment cannot mix private and guest roles through shared variables.
    """
    path=Path(__file__).with_name("r1.json")
    if not path.exists():return None
    target=strict_loads(path.read_bytes())
    if type(target) is not dict or set(target)!={"role","sample"}:
        raise ValueError("Invalid deployment manifest")
    role,sample=target["role"],target["sample"]
    if (env.get("APPWRITE_FUNCTION_API_ENDPOINT")!=OWNER_QA_ENDPOINT or
        env.get("APPWRITE_FUNCTION_PROJECT_ID")!=OWNER_QA_PROJECT or
        role not in ("accounts","demo") or
        env.get("APPWRITE_FUNCTION_ID")!=("ledger-v5" if role=="accounts" else "ledger-demo") or
        (role=="accounts" and sample is not None) or
        (role=="demo" and (not isinstance(sample,str) or not re.fullmatch("[a-f0-9]{64}",sample)))):
        raise ValueError("Incorrect R1 deployment")
    return target


def qualification(env):
    isolated="LEDGER_V5_PREVIEW_ENABLED" in env
    owner="LEDGER_V5_OWNER_QA_ENABLED" in env
    public="LEDGER_V5_PUBLIC_DEMO_ENABLED" in env
    if not isolated and not owner and not public:return None
    if sum((isolated,owner,public))!=1:raise ValueError("Ambiguous qualification gate")
    endpoint=env.get("APPWRITE_FUNCTION_API_ENDPOINT","")
    project=env.get("APPWRITE_FUNCTION_PROJECT_ID","")
    if public:
        if (env["LEDGER_V5_PUBLIC_DEMO_ENABLED"]!="anonymous-demo-only" or
            env.get("LEDGER_V5_PUBLIC_DEMO_DATABASE")!=OWNER_QA_DATABASE or
            endpoint!=OWNER_QA_ENDPOINT or project!=OWNER_QA_PROJECT or
            any(k in env for k in ("LEDGER_V5_ISOLATED_DATABASE","LEDGER_V5_OWNER_QA_DATABASE","LEDGER_V5_OWNER_QA_USERS","LEDGER_V5_OWNER_QA_DEMO_USERS"))):
            raise ValueError("Incorrect public demo environment")
        return endpoint,project,OWNER_QA_DATABASE,frozenset(),frozenset()
    if "LEDGER_V5_PUBLIC_DEMO_DATABASE" in env:raise ValueError("Unexpected demo database")
    if owner:
        if (env["LEDGER_V5_OWNER_QA_ENABLED"]!="owner-internal-qa-only" or
            "LEDGER_V5_ISOLATED_DATABASE" in env or
            endpoint!=OWNER_QA_ENDPOINT or project!=OWNER_QA_PROJECT or
            env.get("LEDGER_V5_OWNER_QA_DATABASE")!=OWNER_QA_DATABASE):
            raise ValueError("Incorrect owner QA environment")
        ids=env.get("LEDGER_V5_OWNER_QA_USERS","").split(",")
        if not 1<=len(ids)<=8 or len(set(ids))!=len(ids) or any(
            not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9._-]{0,35}",uid) for uid in ids
        ):raise ValueError("Explicit owner QA user allowlist required")
        demo_ids=env.get("LEDGER_V5_OWNER_QA_DEMO_USERS","")
        demo_users=demo_ids.split(",") if demo_ids else []
        if len(set(demo_users))!=len(demo_users) or any(uid not in ids for uid in demo_users):
            raise ValueError("Demo identities must be an explicit owner QA subset")
        return endpoint,project,OWNER_QA_DATABASE,frozenset(ids),frozenset(demo_users)
    database=env.get("LEDGER_V5_ISOLATED_DATABASE","")
    if (env["LEDGER_V5_PREVIEW_ENABLED"]!="isolated-qualification-only" or
        "LEDGER_V5_OWNER_QA_DATABASE" in env or "LEDGER_V5_OWNER_QA_USERS" in env or
        "LEDGER_V5_OWNER_QA_DEMO_USERS" in env or
        project==OWNER_QA_PROJECT or database==OWNER_QA_DATABASE or
        not re.fullmatch(r"https://[a-z0-9-]+\.cloud\.appwrite\.io/v1",endpoint) or
        not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9._-]{0,35}",project) or
        not re.fullmatch(r"ledger-normalized-[a-zA-Z0-9]{1,14}",database)):
        raise ValueError("Incorrect isolated qualification environment")
    return endpoint,project,database,None,frozenset()


def account_export_enabled(env,config):
    """Independent isolated-only capability, no owner/public release route."""
    key="LEDGER_V5_ACCOUNT_EXPORT_PREVIEW"
    if key not in env:return False
    if (env[key]!="isolated-read-only" or config is None or config[3] is not None or
        env.get("LEDGER_V5_PREVIEW_ENABLED")!="isolated-qualification-only" or
        "LEDGER_V5_OWNER_QA_ENABLED" in env or "LEDGER_V5_PUBLIC_DEMO_ENABLED" in env):
        raise ValueError("Invalid isolated account export capability")
    return True


def main(context):
    def reply(body,status):return context.res.json(body,status,{"Cache-Control":"no-store"})
    try:
        target=release_target(os.environ)
        if target:
            config=(OWNER_QA_ENDPOINT,OWNER_QA_PROJECT,OWNER_QA_DATABASE,None,frozenset())
            export_enabled=False
        else:
            config=qualification(os.environ)
            export_enabled=account_export_enabled(os.environ,config)
    except ValueError:return reply({"error":"invalid_qualification_configuration"},503)
    if config is None:return reply({"error":"not_enabled"},503)
    endpoint,project,database,qa_users,demo_users=config
    public_demo=target["role"]=="demo" if target else "LEDGER_V5_PUBLIC_DEMO_ENABLED" in os.environ
    accounts=target is not None and not public_demo
    try:
        deadline=time.monotonic()+20
        headers=context.req.headers
        jwt=headers.get("x-appwrite-user-jwt");ephemeral=headers.get("x-appwrite-key")
        if not jwt or not ephemeral:return reply({"error":"authentication_required"},401)
        auth=transport(endpoint,project,{"X-Appwrite-JWT":jwt},deadline)
        try:
            account=auth("GET","/account",None)
            if public_demo:
                anonymous_account(account,auth("GET","/account/sessions/current",None))
            elif accounts:
                session=auth("GET","/account/sessions/current",None)
                regular_actor(account,session,time.time())
        except HTTPFailure as e:
            return reply({"error":"authentication_required" if e.status in (401,403) else "provider_unavailable"},401 if e.status in (401,403) else 503)
        except (ConnectionError,TimeoutError):return reply({"error":"provider_unavailable"},503)
        uid,created=verified_identity(account)
        is_demo=public_demo or uid in demo_users
        # Anonymous accounts remain forbidden for normal account/book RPCs.
        # The only exception is a separately preapproved disposable demo ID.
        if not is_demo and (not isinstance(account.get("email"),str) or not account["email"]):
            return reply({"error":"authentication_required"},401)
        if not public_demo and qa_users is not None and uid not in qa_users:
            return reply({"error":"permission_denied"},403)
        expiry=demo_expiry(created) if is_demo else None
        check_demo_expiry(expiry)
        raw=context.req.body_text
        if not isinstance(raw,str) or len(raw.encode())>1024*1024:return reply({"error":"request_too_large"},413)
        body=strict_loads(raw)
        op=body.get("o") if type(body) is dict else None
        if type(op) is not str:raise ValueError("Operation required")
        if op in LIFECYCLE_OPS and not accounts:raise PermissionError("Account management unavailable")
        if is_demo:
            if op not in ("demo_open","demo_page","demo_save"):return reply({"error":"permission_denied"},403)
        elif op in ("demo_open","demo_page","demo_save"):return reply({"error":"permission_denied"},403)
        if op in EXPORT_OPS:
            if not export_enabled or is_demo:return reply({"error":"permission_denied"},403)
            # JWT-only Account.get and current session metadata, never a body
            # actor or role. No owner/public production route can enable this.
            try:session=auth("GET","/account/sessions/current",None)
            except HTTPFailure as e:
                return reply({"error":"authentication_required" if e.status in (401,403) else "provider_unavailable"},401 if e.status in (401,403) else 503)
            regular_actor(account,session,time.time())
        allowed=(target["sample"] or "") if target else os.getenv("LEDGER_V5_REVIEWED_SEED_SHA","")
        if allowed and not re.fullmatch("[a-f0-9]{64}",allowed):return reply({"error":"invalid_seed_configuration"},503)
        request=transport(endpoint,project,{"X-Appwrite-Key":ephemeral},deadline)
        if accounts:
            db=LifecycleTables(request,database,account,prefix=R1_PREFIX)
            if op in LIFECYCLE_OPS:
                status,payload=lifecycle_dispatch(db,account,session,body,R1_POLICY,time.time())
                return reply({"result":payload} if status<300 else payload,status)
            if op in ("seed","open","example") and isinstance(body.get("name"),str) and body["name"].startswith("ru-2026:"):
                raise PermissionError("Internal fixture unavailable")
            db.generation_row(allow_missing=True)
        else:
            db=Tables(request,database,prefix=R1_PREFIX if target else "")
        profile=("de-2026" if target else os.getenv("LEDGER_V5_REVIEWED_EXAMPLE_CONFIG","")) if is_demo else None
        if is_demo and (profile not in REVIEWED_DEMO_PROFILES or not allowed):return reply({"error":"invalid_seed_configuration"},503)
        store=Store(db,Registry(db),approved_seeds={allowed}if allowed else (),demo_expires_at=expiry,provider_endpoint=endpoint,demo_profile=profile)
        snapshot=reviewed_example(store,profile) if is_demo else None
        if is_demo and op=="demo_open":
            if set(body)!={"o","config"}:raise PermissionError("Demo operation unavailable")
            if body["config"]!=profile:raise KeyError("Reviewed cloud example unavailable")
        if public_demo:admit(db,account,profile,allowed,create=op=="demo_open")
        if op in EXPORT_OPS:result=export_dispatch(store,account,body)
        else:result=demo_dispatch(store,account,body,snapshot) if is_demo else dispatch(store,account,body)
        if accounts:db.generation_row(allow_missing=True)
        return reply({"result":result},200)
    except DemoThrottled:return reply({"error":"demo_save_rate_limited"},429)
    except Conflict:return reply({"error":"stale_or_conflicting_revision"},409)
    except Unresolved:return reply({"error":"unresolved_publication_reopen_or_retry_exact"},503)
    except StorageAuthorizationRequired:return reply({"error":"storage_authorization_unverified"},403)
    except PermissionError:return reply({"error":"permission_denied"},403)
    except KeyError:return reply({"error":"private_record_or_config_unavailable"},404)
    except (ValueError,TypeError,AttributeError):return reply({"error":"invalid_or_unsupported_request"},400)
    except (HTTPFailure,ConnectionError,TimeoutError):return reply({"error":"provider_unavailable"},503)
