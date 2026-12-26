"""Appwrite function entrypoint; disabled by default; do not deploy to production."""
import json
import os
import re
import time
from http.client import HTTPException
from urllib.request import Request, build_opener, HTTPRedirectHandler
from urllib.error import HTTPError, URLError

from appwrite_backend import AppwriteStore, HTTPFailure
from prototype import Conflict, canonical, strict_loads


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


def transport(endpoint, project, authorization, deadline=None):
    if not re.fullmatch(r"https://[a-z0-9-]+\.cloud\.appwrite\.io/v1",endpoint):
        raise ValueError("Fixed Appwrite regional HTTPS endpoint required")
    opener=build_opener(NoRedirect())
    deadline=time.monotonic()+20 if deadline is None else deadline
    headers={"X-Appwrite-Project":project,"Content-Type":"application/json","Accept":"application/json",**authorization}
    def request(method,path,body):
        if not path.startswith("/") or "\r" in path or "\n" in path:
            raise ValueError("Invalid request path")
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
        except HTTPError as e:
            raise HTTPFailure(e.code) from None
        except (URLError,TimeoutError,HTTPException,ConnectionError):
            raise ConnectionError("Provider transport unavailable") from None
    return request


def main(context):
    """Authenticated Appwrite runtime context; no request-selected identity or key."""
    def reply(body,status):
        return context.res.json(body,status,{"Cache-Control":"no-store"})
    if os.getenv("LEDGER_SEGMENTED_PREVIEW_ENABLED")!="isolated-qualification-only":
        return reply({"error":"not_enabled"},503)
    try:
        deadline=time.monotonic()+20
        headers=context.req.headers
        jwt=headers.get("x-appwrite-user-jwt")
        ephemeral=headers.get("x-appwrite-key")
        if not jwt or not ephemeral:return reply({"error":"authentication_required"},401)
        endpoint=os.environ["APPWRITE_FUNCTION_API_ENDPOINT"]
        project=os.environ["APPWRITE_FUNCTION_PROJECT_ID"]
        secret=os.environ["LEDGER_SEGMENTED_NAMESPACE_SECRET"]
        isolated=os.environ["LEDGER_SEGMENTED_ISOLATED_DATABASE"]
        if not re.fullmatch("[a-f0-9]{64}",secret):
            return reply({"error":"not_configured"},503)
        # Verify through Appwrite itself with JWT-only client, separate from
        # privileged server request key. Never trust body or user-id header.
        try:
            account=transport(endpoint,project,{"X-Appwrite-JWT":jwt},deadline)("GET","/account",None)
        except HTTPFailure as e:
            if e.status in (401,403):return reply({"error":"authentication_required"},401)
            return reply({"error":"provider_unavailable"},503)
        except (ConnectionError,TimeoutError):return reply({"error":"provider_unavailable"},503)
        principal=account.get("$id")
        if not isinstance(principal,str) or not principal or not isinstance(account.get("email"),str) or not account["email"] or account.get("status") is False:return reply({"error":"authentication_required"},401)
        raw=context.req.body_text
        if not isinstance(raw,str) or len(raw.encode())>1024*1024:return reply({"error":"request_too_large"},413)
        body=strict_loads(raw)
        if not isinstance(body,dict) or set(body)!={"operation","request"} or not isinstance(body["request"],dict):
            return reply({"error":"invalid_request"},400)
        request=transport(endpoint,project,{"X-Appwrite-Key":ephemeral},deadline)
        provider=AppwriteStore(request,isolated,bytes.fromhex(secret))
        result=provider.handle(principal,body["operation"],body["request"])
        return reply({"result":result},200)
    except Conflict:return reply({"error":"publication_conflict_or_retry"},409)
    except PermissionError:return reply({"error":"permission_denied"},403)
    except KeyError:return reply({"error":"private_record_or_config_unavailable"},404)
    except (ValueError,TypeError,AttributeError):return reply({"error":"invalid_or_unsupported_request"},400)
    except (HTTPFailure,ConnectionError,TimeoutError):return reply({"error":"provider_unavailable"},503)
