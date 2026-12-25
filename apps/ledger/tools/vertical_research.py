#!/usr/bin/env python3
"""Offline review of primary-source vertical research; never fetches or updates vendor offers."""
import argparse
import datetime
import json
import re
import sys
from pathlib import Path
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[3]
DATA = ROOT / "apps/ledger/docs/research/vertical-evidence.json"
PAGE = DATA.with_name("vertical-priorities.md")
SECTORS = {"commerce", "hospitality", "workshop", "electronics", "rentals",
           "salons", "sport", "field", "cleaning"}
PERIODS = {"month": "/month", "month_equivalent_annual": "/month on annual billing", "transaction": "/transaction"}
STUDY = ("sector", "buyer_hypothesis", "manual_task_hypothesis", "orion_tested_or_adjacent",
         "release_blocker", "portability_check", "privacy_boundary", "required_integrations")


def ensure(condition, reason):
    if not condition: raise ValueError(reason)


def validate(data):
    ensure(data["schema"] == "orion-public-vertical-research-v1"
           and data["observation_kind"] == "first_party_public_offers_only", "research schema")
    rows = data["sectors"]
    ensure(len(rows) == len(SECTORS) and {r["id"] for r in rows} == SECTORS, "sector roster")
    ranks = [r["pilot_rank"] for r in rows if r["pilot_rank"] is not None]
    ensure(all(type(v) is int for v in ranks) and sorted(ranks) == [1,2,3], "three distinct pilot priorities")
    keys = set()
    for r in rows:
        ensure(r["willingness_to_pay"] == "unmeasured", "public offers cannot prove willingness to pay")
        ensure(all(isinstance(r[k], str) and r[k].strip() for k in STUDY), "missing research question or live gate")
        if r["pilot_rank"] is not None: ensure(r["repo_evidence"], "priority requires reproducible local proof")
        for f in r["repo_evidence"]:
            ensure(not Path(f).is_absolute() and ".." not in Path(f).parts and (ROOT/f).is_file(), "missing repository evidence")
        source_ids = set()
        for s in r["sources"]:
            ensure(re.fullmatch(r"[a-z0-9-]+", s["id"]) and s["id"] not in keys, "duplicate or invalid source")
            keys.add(s["id"]);source_ids.add(s["id"])
            url = urlsplit(s["url"])
            ensure(url.scheme == "https" and url.netloc and not url.username and not url.password and
                   not url.query and not url.fragment, "expected canonical HTTPS source")
            ensure(s["publisher"].strip() and s["observation"].strip(), "missing publisher or scoped observation")
            ensure(datetime.date.fromisoformat(s["checked_utc"]).isoformat() == s["checked_utc"], "observation date")
        ensure(r["offers"] and source_ids, "missing public comparison")
        for o in r["offers"]:
            ensure(re.fullmatch(r"[a-z0-9-]+", o["id"]) and o["id"] not in keys, "duplicate or invalid offer")
            keys.add(o["id"])
            ensure(o["source"] in source_ids and o["terms"].strip() and o["market"].strip(), "price provenance and scope")
            ensure(o["kind"] in {"public_numeric", "quote_only", "not_public"}, "offer kind")
            if o["kind"] != "public_numeric":
                ensure(o["fixed_minor"] is None and o["variable_basis_points"] is None and o["period"] is None
                       and o["currency"] is None, "quote-only price cannot retain old numeric assertions")
            else:
                ensure(o["period"] in PERIODS and o["currency"] in {"EUR","USD","GBP"}, "period or qualified currency")
                ensure(type(o["fixed_minor"]) is int and o["fixed_minor"] >= 0 and type(o["variable_basis_points"]) is int
                       and 0 <= o["variable_basis_points"] <= 10000, "nonnegative integer minor units and basis points")
                ensure(not o["variable_basis_points"] or o["period"] == "transaction", "percent fee must not masquerade as monthly price")
    return data


def format_minor(n): return f"{n//100}.{n%100:02d}"


def render(data):
    validate(data)
    newest = max(s["checked_utc"] for r in data["sectors"] for s in r["sources"])
    out = ["# Which operator workflow should Orion test first?", "",
           f"Latest public-source observation: **{newest} UTC**. Nine sectors; no operators contacted, no observed purchases, no real records. "
           "Prices are scoped first-party offers, not a feature-equivalent comparison, market size, Orion pricing, tax advice, or willingness to pay.",
           "", "## Recommendation",
           "", "1. **Commerce:** test the reserve/release loop first. An operator can exercise it from the real desktop without assuming a carrier, payment or external stock write.",
           "2. **Hospitality:** separately test a paid stay with an overridden nightly price through backup and recovery. It exercises real Lodge behavior but stops before invoicing or channel distribution.",
           "3. **Vehicle workshop:** test whether an adviser can reconcile an estimate to actual parts and labor. The CLI and unsolved tire custody limit its current applicability.",
           "", "This ranks existing executable evidence and distance to a *safe pilot*, not sectors by commercial demand. "
           "No authenticated pilot, buyer authority, budget, switching cost or price acceptance was established. "
           "Before commercial ranking, independently establish who pays, what they pay now (with term and unit), why they would switch, acceptable migration loss and an explicit budget range. "
           "If evidence is absent, willingness to pay remains **unknown**, including for the top three.",
           "", "## Source and update contract", "",
           "The [machine-readable source](vertical-evidence.json) separates observations, prices, engineering evidence and research hypotheses. "
           "An observation date is not a contract or price effective date. Do not compare EUR and USD by silently converting currencies, or compare fees per transaction to subscriptions. "
           "A future update job can propose a diff to one stable source/offer ID with a new checked date and exact currency, unit, term and qualifiers. "
           "A human must inspect the supplier page, geography and wording; no scraping credentials, automated outreach, vendor sign-up, source rewrite, legal change or price publication occurs here.",
           "", "Run `python3 -IB apps/ledger/tools/vertical_research.py --check`. "
           "Pass `--compare PREVIOUS.json` for sorted changed field paths; `--render` prints the generated page without writing. "
           "If a price becomes quote-only or unpublished, change its kind and clear the currency, period and numeric fields in a reviewed change; never enter zero as an unknown price.",
           "", "## Evidence and limits by sector"]
    for r in sorted(data["sectors"], key=lambda a:(a["pilot_rank"] or 10,a["id"])):
        out.extend(["", "### " + ((str(r["pilot_rank"])+". ") if r["pilot_rank"] else "Defer: ") + r["sector"], "",
                    "**Buyer / task to test (hypothesis):** "+r["buyer_hypothesis"]+" "+r["manual_task_hypothesis"], "",
                    "**What Orion has:** "+r["orion_tested_or_adjacent"]+ " **Release gap:** "+r["release_blocker"], "",
                    "**Portability:** "+r["portability_check"]+" **Data boundary:** "+r["privacy_boundary"], "",
                    "**Integrations to prove:** "+r["required_integrations"], ""])
        for o in r["offers"]:
            s = next(s for s in r["sources"] if s["id"] == o["source"])
            if o["kind"] == "public_numeric":
                price = o["currency"]+" "+format_minor(o["fixed_minor"])+PERIODS[o["period"]]
                if o["variable_basis_points"]: price += " + "+format_minor(o["variable_basis_points"])+"%"
            else:
                price = "quote only" if o["kind"] == "quote_only" else "no public numeric price"
            out.append(f"- [{s['publisher']}]({s['url']}) ({o['market']}): **{price}**. {o['terms']}")
        for s in r["sources"]:
            out.append(f"- [{s['publisher']}: {s['id']}]({s['url']}), checked {s['checked_utc']}: {s['observation']}")
        if r["repo_evidence"]:
            out.append("- Orion evidence: "+", ".join(f"[{Path(path).name}](../../../../{path})" for path in r["repo_evidence"])+".")
    return "\n".join(out)+"\n"


def index(data):
    validate(data); result = {}
    for row in data["sectors"]:
        prefix = row["id"]+"/"
        for k,v in row.items():
            if k in {"sources","offers"}:
                for record in v:
                    for col,val in record.items(): result[prefix+k+"/"+record["id"]+"/"+col] = val
            elif k != "id": result[prefix+k] = v
    return result


def changes(old, new):
    a,b=index(old),index(new)
    return sorted(k for k in a.keys()|b.keys() if k not in a or k not in b or a[k]!=b[k])


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__); g=ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--check", action="store_true");g.add_argument("--render",action="store_true")
    g.add_argument("--compare",type=Path);args=ap.parse_args()
    try:
        data=validate(json.loads(DATA.read_text()))
        if args.check:
            ensure(PAGE.read_text() == render(data), "research page is stale; render and review the diff")
            print("Nine sectors: public-source prices, explicit evidence limits and pilot order verified.")
        elif args.render: sys.stdout.write(render(data))
        else:
            for path in changes(json.loads(args.compare.read_text()),data): print(path)
    except (ValueError,TypeError,KeyError,OSError) as exc: ap.exit(1,str(exc)+"\n")
