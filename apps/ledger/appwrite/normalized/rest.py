"""Documented TablesDB REST adapter for v5; injected server transport only."""
import json
import re
from urllib.parse import urlencode

from store import Conflict,Unresolved,MAX_DATA_OPS,canonical,check_demo_expiry


class HTTPFailure(Exception):
    def __init__(self,status):
        self.status=status
        super().__init__(f"Provider HTTP {status}")


class Tables:
    def __init__(self,request,database,*,prefix=""):
        if not re.fullmatch(r"ledger-normalized-[a-zA-Z0-9]{1,14}",database):
            raise ValueError("Isolated v5 qualification database required")
        if prefix and not re.fullmatch(r"[a-z][a-z0-9]{0,6}_",prefix):
            raise ValueError("Invalid table namespace")
        self.request,self.database,self.prefix=request,database,prefix
        self.budget=400
    def table_id(self,table):
        if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9._-]{0,35}",table) or len(self.prefix+table)>36:
            raise ValueError("Invalid table")
        return self.prefix+table
    def _path(self,table,row=None):
        return f"/tablesdb/{self.database}/tables/{self.table_id(table)}/rows"+("/"+row if row is not None else "")
    def get(self,table,row):
        if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9._-]{0,35}",row):raise ValueError("Invalid row ID")
        try:return self.request("GET",self._path(table,row),None)
        except HTTPFailure as e:
            if e.status==404:return None
            raise
    def delete(self,table,row):
        """Operator cleanup only; public dispatch never calls this."""
        if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9._-]{0,35}",row):raise ValueError("Invalid row ID")
        try:self.request("DELETE",self._path(table,row),None)
        except HTTPFailure as e:
            if e.status!=404:raise
    def _page(self,table,filters,order,limit,cursor=None,match=None):
        self.budget-=1
        if self.budget<0:raise ValueError("Provider page budget exceeded")
        if not filters:raise ValueError("Unscoped query forbidden")
        queries=[{"method":"equal","attribute":k,"values":[v]} for k,v in sorted(filters.items())]
        if match:
            field,values=match
            queries.append({"method":"equal","attribute":field,"values":values})
        if order:
            field,direction=order
            queries.append({"method":"orderAsc" if direction=="ASC" else "orderDesc","attribute":field})
        queries.append({"method":"limit","values":[limit]})
        if cursor:queries.append({"method":"cursorAfter","values":[cursor]})
        query=urlencode([("ttl","0"),("total","false")]+[("queries[]",canonical(q).decode())for q in queries])
        out=self.request("GET",self._path(table)+"?"+query,None)["rows"]
        if not isinstance(out,list) or len(out)>limit:raise ValueError("Invalid row page")
        if any(any(row.get(k)!=v for k,v in filters.items()) for row in out):raise PermissionError("Unscoped provider response")
        if match and any(row.get(match[0]) not in match[1] for row in out):raise PermissionError("Unmatched provider response")
        return out
    def list(self,table,filters,order=None,limit=1):
        return self._page(table,filters,order,limit)
    def matches(self,table,filters,field,ids):
        """One indexed existence read for exact native reference ID(s)."""
        if field in filters or not isinstance(ids,(list,tuple)) or not 1<=len(ids)<=MAX_DATA_OPS or any(type(i) is not int or not 1<=i<=2147483647 for i in ids) or len(set(ids))!=len(ids):
            raise ValueError("Invalid bounded reference query")
        return self._page(table,filters,None,1,match=(field,sorted(ids)))
    def page(self,table,filters,order,limit,cursor=None):
        return self._page(table,filters,order,limit,cursor)
    def all(self,table,filters,order=None):
        result=[];seen=set();cursor=None
        while True:
            page=self._page(table,filters,order,24,cursor)
            if not page:break
            for row in page:
                rid=row["$id"]
                if rid in seen:raise ValueError("Duplicate provider page")
                seen.add(rid);result.append(row)
            cursor=page[-1]["$id"]
        return result
    def create(self,table,row,data):
        try:
            result=self.request("POST",self._path(table),{"rowId":row,"data":data,"permissions":[]})
            if result.get("$id")!=row or result.get("$permissions")!=[] or any(result.get(k)!=v for k,v in data.items()):
                raise Unresolved("Create acknowledgment malformed")
            return result
        except HTTPFailure as e:
            if e.status==409:raise Conflict("Duplicate immutable row") from None
            raise Unresolved("Create not acknowledged") from None
    def bulk_create(self,table,rows):
        if not 1<=len(rows)<=50:raise ValueError("Bounded seed bulk")
        try:
            result=self.request("POST",self._path(table),{"rows":rows})
            if {r.get("$id")for r in result.get("rows",[])}!={r["$id"]for r in rows}:
                raise Unresolved("Bulk create acknowledgment malformed")
        except HTTPFailure as e:
            if e.status==409:raise Conflict("Duplicate seed row") from None
            raise Unresolved("Bulk stage not acknowledged") from None
    def _rollback_pending(self,tx_path):
        try:
            status=self.request("GET",tx_path,None)
            if status.get("status")=="pending":
                self.request("PATCH",tx_path,{"rollback":True})
        except (HTTPFailure,ConnectionError,TimeoutError,Unresolved):
            pass  # pending stage expires; never commit staged unknown work
    def atomic(self,ops,expires_at=None):
        check_demo_expiry(expires_at)
        if not 1<=len(ops)<=MAX_DATA_OPS+1:raise ValueError("Atomic operation budget exceeded")
        # No upsert, bulk delete or mutable head. Stage one deterministic
        # revision create and all per-row mutations in the same transaction.
        operations=[]
        for action,t,row,data in ops:
            if action not in ("create","update","delete"):raise ValueError("Unsupported atomic operation")
            entry={"action":action,"databaseId":self.database,"tableId":self.table_id(t),"rowId":row}
            if action=="create":entry["data"]={**data,"$permissions":[]}
            elif action=="update":entry["data"]=data
            # TablesDB validates data when present; a single-row delete has
            # no data payload. Even an empty object is rejected at stage.
            operations.append(entry)
        try:
            tx=self.request("POST","/tablesdb/transactions",{})
            txid=tx["$id"]
            if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9._-]{0,35}",txid):raise ValueError("Invalid transaction identity")
        except (HTTPFailure,ConnectionError,TimeoutError,KeyError):
            raise Unresolved("Cannot create transaction") from None
        path="/tablesdb/transactions/"+txid
        try:check_demo_expiry(expires_at)
        except PermissionError:
            self._rollback_pending(path);raise
        try:
            self.request("POST",path+"/operations",{"operations":operations})
            state=self.request("GET",path,None)
            if state.get("$id")!=txid or state.get("status")!="pending" or type(state.get("operations")) is not int or state["operations"]!=len(operations):raise Unresolved("Unknown or incomplete transaction stage")
        except (HTTPFailure,ConnectionError,TimeoutError,Unresolved):
            self._rollback_pending(path)
            raise Unresolved("Stage not acknowledged; no commit attempted") from None
        # No new commit request after demo expiry. Roll back only a
        # transaction whose staged pending state was verified above.
        try:check_demo_expiry(expires_at)
        except PermissionError:
            self._rollback_pending(path);raise
        try:
            result=self.request("PATCH",path,{"commit":True})
            if result.get("$id")!=txid or result.get("status")!="committed":raise Unresolved("Commit status not confirmed")
        except HTTPFailure as e:
            if e.status==409:raise Conflict("Atomic revision conflict") from None
            raise Unresolved("Atomic commit not confirmed") from None
        except (ConnectionError,TimeoutError):
            raise Unresolved("Atomic commit not confirmed") from None
        # Never roll back unknown commit; caller resolves exact receipt.
