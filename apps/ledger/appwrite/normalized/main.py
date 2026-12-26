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

from store import Store,Conflict,Unresolved,canonical,digest
from rest import Tables,HTTPFailure
from registry import Registry,verified_identity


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
                if len(raw)>2*1024*1024:raise ConnectionError("Provider response too large")
                try: result=strict_loads(raw)
                except (ValueError,UnicodeDecodeError):raise ConnectionError("Unconfirmed provider response") from None
                if not isinstance(result,dict):raise ConnectionError("Unconfirmed provider response")
                return result
        except HTTPError as e:raise HTTPFailure(e.code)from None
        except (URLError,TimeoutError,HTTPException,ConnectionError):raise ConnectionError("Provider unavailable")from None
    return request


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
        config=os.getenv("LEDGER_V5_REVIEWED_EXAMPLE_CONFIG","")
        if config!="ru-2026" or body["config"]!=config or not isinstance(body["name"],str) or not body["name"].startswith(config+":"):
            raise KeyError("Reviewed cloud example unavailable")
        path=Path(__file__).with_name("reviewed-example.json")
        if not path.is_file() or path.stat().st_size>1024*1024:raise KeyError("Reviewed cloud example unavailable")
        snapshot=strict_loads(path.read_text(encoding="utf-8"))
        if digest(snapshot) not in store.approved_seeds:raise KeyError("Reviewed cloud example unavailable")
        return store.seed(account,body["name"],body["t"],snapshot)
    if op=="save" and {"o","b","r","t","p"}<=set(body)<={"o","b","r","t","p","q","h"}:
        return store.save(account,body["b"],body["r"],body["t"],body["p"],body.get("q"),body.get("h"))
    raise ValueError("Unknown or malformed RPC")


# Public owner project identity, never an API key. The owner-internal QA
# gate cannot accidentally select a different project, region or database.
OWNER_QA_ENDPOINT="https://fra.cloud.appwrite.io/v1"
OWNER_QA_PROJECT="6b2eb951002b271cdaaa"
OWNER_QA_DATABASE="ledger-normalized-v5"


def qualification(env):
    isolated="LEDGER_V5_PREVIEW_ENABLED" in env
    owner="LEDGER_V5_OWNER_QA_ENABLED" in env
    if not isolated and not owner:return None
    if isolated and owner:raise ValueError("Ambiguous qualification gate")
    endpoint=env.get("APPWRITE_FUNCTION_API_ENDPOINT","")
    project=env.get("APPWRITE_FUNCTION_PROJECT_ID","")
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
        return endpoint,project,OWNER_QA_DATABASE,frozenset(ids)
    database=env.get("LEDGER_V5_ISOLATED_DATABASE","")
    if (env["LEDGER_V5_PREVIEW_ENABLED"]!="isolated-qualification-only" or
        "LEDGER_V5_OWNER_QA_DATABASE" in env or "LEDGER_V5_OWNER_QA_USERS" in env or
        project==OWNER_QA_PROJECT or database==OWNER_QA_DATABASE or
        not re.fullmatch(r"https://[a-z0-9-]+\.cloud\.appwrite\.io/v1",endpoint) or
        not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9._-]{0,35}",project) or
        not re.fullmatch(r"ledger-normalized-[a-zA-Z0-9]{1,14}",database)):
        raise ValueError("Incorrect isolated qualification environment")
    return endpoint,project,database,None


def main(context):
    def reply(body,status):return context.res.json(body,status,{"Cache-Control":"no-store"})
    try:config=qualification(os.environ)
    except ValueError:return reply({"error":"invalid_qualification_configuration"},503)
    if config is None:return reply({"error":"not_enabled"},503)
    endpoint,project,database,qa_users=config
    try:
        deadline=time.monotonic()+20
        headers=context.req.headers
        jwt=headers.get("x-appwrite-user-jwt");ephemeral=headers.get("x-appwrite-key")
        if not jwt or not ephemeral:return reply({"error":"authentication_required"},401)
        try:account=transport(endpoint,project,{"X-Appwrite-JWT":jwt},deadline)("GET","/account",None)
        except HTTPFailure as e:
            return reply({"error":"authentication_required" if e.status in (401,403) else "provider_unavailable"},401 if e.status in (401,403) else 503)
        except (ConnectionError,TimeoutError):return reply({"error":"provider_unavailable"},503)
        uid,_=verified_identity(account)
        if not isinstance(account.get("email"),str) or not account["email"]:
            return reply({"error":"authentication_required"},401)
        # Appwrite execute ACL must additionally be restricted to these
        # disposable QA users. The verified token, not request headers/body,
        # selects ownership and permission; no broad owner-project release.
        if qa_users is not None and uid not in qa_users:
            return reply({"error":"permission_denied"},403)
        raw=context.req.body_text
        if not isinstance(raw,str) or len(raw.encode())>1024*1024:return reply({"error":"request_too_large"},413)
        body=strict_loads(raw)
        allowed=os.getenv("LEDGER_V5_REVIEWED_SEED_SHA","")
        if allowed and not re.fullmatch("[a-f0-9]{64}",allowed):return reply({"error":"invalid_seed_configuration"},503)
        db=Tables(transport(endpoint,project,{"X-Appwrite-Key":ephemeral},deadline),database)
        store=Store(db,Registry(db),approved_seeds={allowed}if allowed else ())
        return reply({"result":dispatch(store,account,body)},200)
    except Conflict:return reply({"error":"stale_or_conflicting_revision"},409)
    except Unresolved:return reply({"error":"unresolved_publication_reopen_or_retry_exact"},503)
    except PermissionError:return reply({"error":"permission_denied"},403)
    except KeyError:return reply({"error":"private_record_or_config_unavailable"},404)
    except (ValueError,TypeError,AttributeError):return reply({"error":"invalid_or_unsupported_request"},400)
    except (HTTPFailure,ConnectionError,TimeoutError):return reply({"error":"provider_unavailable"},503)
