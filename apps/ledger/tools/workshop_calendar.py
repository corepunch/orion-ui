#!/usr/bin/env python3
"""Read-only local scheduling for the optional Workshop pilot; never writes/approves a booking."""
import argparse
from datetime import date, datetime, time, timedelta, timezone
from html import escape
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
from zoneinfo import ZoneInfo, ZoneInfoNotFoundError

EPOCH = datetime(1970, 1, 1, tzinfo=timezone.utc)
# Match Workshop's existing absolute UTC-minute limits (not a local year cutoff).
MAX_MINUTE = 68_374_080
MINUTE = timedelta(minutes=1)
QUERY = Path(__file__).with_name('workshop_calendar_query.lua').resolve()


def utc_minute(instant):
    n, remainder = divmod(instant.astimezone(timezone.utc) - EPOCH, MINUTE)
    if remainder or not 0 <= n <= MAX_MINUTE:
        raise ValueError('instant outside the supported UTC-minute range')
    return n


def displayed(minute, zone):
    return (EPOCH + minute * MINUTE).astimezone(zone).isoformat(timespec='minutes')


def resolve(value, zone, fold=None):
    """Validate both UTC->local round trips before accepting a user-supplied wall time."""
    if not re.fullmatch(r'\d{4}-\d{2}-\d{2}T\d{2}:\d{2}(?:Z|[+-]\d{2}:\d{2})?', value):
        raise ValueError('use YYYY-MM-DDTHH:MM, optionally with its numeric offset')
    if value[-6:-5] in ('+', '-') and (int(value[-5:-3]) > 23 or int(value[-2:]) > 59):
        raise ValueError('invalid numeric offset')
    if value.endswith('-00:00'):
        raise ValueError('unknown UTC offset -00:00 is not a disambiguation')
    target = datetime.fromisoformat(value.replace('Z', '+00:00'))
    wall = target.replace(tzinfo=None)
    choices = {}
    for f in (0, 1):
        instant = wall.replace(tzinfo=zone, fold=f).astimezone(timezone.utc)
        back = instant.astimezone(zone)
        if back.replace(tzinfo=None) == wall and back.fold == f:
            choices[f] = back
    if not choices:
        raise ValueError('this local minute does not exist in the selected zone')
    if fold is not None and (len(choices) != 2 or fold not in choices):
        raise ValueError('--fold only applies to an actual repeated local minute')
    if target.tzinfo is not None:
        choices = {k:v for k,v in choices.items() if v.utcoffset() == target.utcoffset()}
        if not choices:
            raise ValueError('explicit UTC offset does not match the zone at this local minute')
    if fold is not None:
        if fold not in choices:
            raise ValueError('supplied offset conflicts with fold')
        choices = {fold:choices[fold]}
    if len(choices) != 1:
        options = ', '.join(f'fold={k}: {v.isoformat(timespec="minutes")}' for k,v in choices.items())
        raise ValueError(f'ambiguous local minute; supply the matching numeric offset or fold ({options})')
    return utc_minute(next(iter(choices.values())))


def day_limits(day, zone):
    # Midnight transitions do exist. We refuse missing/ambiguous boundaries
    # rather than silently displaying the wrong part of the preceding day.
    return [resolve(datetime.combine(d, time()).isoformat(timespec='minutes'), zone)
            for d in (day, day + timedelta(days=1))]


def select(journal, first, last, resources, lua=None):
    if not 0 <= first < last <= MAX_MINUTE or last-first > 44_640:
        raise ValueError('invalid UTC interval; select at most 31 elapsed days')
    runtime = lua or shutil.which('lua5.4') or shutil.which('lua')
    if not runtime:
        raise ValueError('the optional Workshop operator tool requires Lua 5.4+')
    # The existing Workshop state machine validates/replays the source. Never
    # reimplement its booking/cancellation semantics or read customer data here.
    out = subprocess.run([runtime, str(QUERY), str(journal), str(first), str(last), *resources],
                         stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=15, check=False)
    if out.returncode:
        raise ValueError('unable to verify the selected journal, interval or resource IDs')
    return json.loads(out.stdout)


def intervals(first, last, slots):
    """Complement of the union of half-open occupied intervals."""
    cursor = first
    for s in slots:  # ordered by the workshop state machine
        a, b = max(first, s['start_min']), min(last, s['end_min'])
        if b <= a:
            continue
        if a > cursor:
            yield cursor, a
        cursor = max(cursor,b)
    if cursor < last:
        yield cursor,last


def segment(a,b,z):
    return {'start_min':a,'end_min':b,'start':displayed(a,z),'end':displayed(b,z),'elapsed_minutes':b-a}


def view(journal, day, span, zone, resources, lua=None):
    if not re.fullmatch(r'\d{4}-\d{2}-\d{2}', day):
        raise ValueError('use YYYY-MM-DD for the requested civil date')
    d=date.fromisoformat(day); count=7 if span=='week' else 1
    if count==7:
        d -= timedelta(days=d.weekday())
    days=[(d+timedelta(days=i),day_limits(d+timedelta(days=i),zone)) for i in range(count)]
    data=select(journal,days[0][1][0],days[-1][1][1],resources,lua)
    result={'zone':zone.key,'source_revision':data['revision'],'span':span,'days':[]}
    for label,(a,b) in days:
        rows=[]
        for r in data['resources']:
            busy=[]; matching=[s for s in data['slots'] if r['id'] in s['resources']]
            for s in matching:
                x,y=max(a,s['start_min']),min(b,s['end_min'])
                if x<y:
                    busy.append(dict(segment(x,y,zone),id=s['id'],kind=s['kind']))
            rows.append(dict(r,occupied=busy,unbooked=[segment(x,y,zone) for x,y in intervals(a,b,matching)]))
        result['days'].append({'date':label.isoformat(),'elapsed_minutes':b-a,'resources':rows})
    return result


def as_html(data):
    esc=lambda v:escape(str(v),quote=True)
    chunks=['<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">',
            '<title>Workshop availability</title><style>body{font:16px system-ui;max-width:76rem;margin:2rem auto;padding:0 1rem;color:#172734;background:#faf9f5}h1{letter-spacing:-.04em}h2{border-bottom:2px solid #536a74;padding-bottom:.3rem}table{width:100%;border-collapse:collapse;table-layout:fixed}td,th{padding:.6rem;text-align:left;vertical-align:top;overflow-wrap:anywhere;border-bottom:1px solid #cad2d5}small{color:#405562}.slot{padding:.3rem .5rem;display:block;margin:.2rem 0;background:#dfedf2}.block{background:#f4dfca}.free{color:#315d3b;display:block;margin:.3rem 0}</style>',
            '<h1>Workshop availability</h1>',f'<p>{esc(data["zone"])} · source revision {data["source_revision"]}. Read-only. Unbooked time is not a working-hours promise.</p>']
    def label(s):
        # Show both offsets; 02:15 +02:00 and 02:15 +01:00 are distinct.
        end = s['end'][11:] if s['end'][:10] == s['start'][:10] else s['end'].replace('T', ' ')
        return f'{esc(s["start"][11:])} → {esc(end)} ({s["elapsed_minutes"]} min)'
    for d in data['days']:
        chunks.append(f'<section><h2>{esc(d["date"])} <small> · {d["elapsed_minutes"]} elapsed minutes</small></h2><table><thead><tr><th>Resource</th><th>Occupied</th><th>Unbooked</th></tr></thead><tbody>')
        for r in d['resources']:
            busy=''.join('<span class="slot '+('block' if x['kind']=='unavailable' else '')+'">'+esc(x['id'])+'<br>'+label(x)+'</span>' for x in r['occupied']) or 'None'
            free=''.join('<span class="free">'+label(x)+'</span>' for x in r['unbooked']) or 'None'
            chunks.append(f'<tr><td><strong>{esc(r["name"])}</strong><br><small>{esc(r["id"])} · {esc(r["kind"])}</small></td><td>{busy}</td><td>{free}</td></tr>')
        chunks.append('</tbody></table></section>')
    return ''.join(chunks)+'</html>'


def main(argv=None):
    p=argparse.ArgumentParser(description=__doc__); cmd=p.add_subparsers(dest='op',required=True)
    one=cmd.add_parser('resolve',help='resolve a local minute with its IANA zone');one.add_argument('local');one.add_argument('--fold',type=int,choices=(0,1))
    v=cmd.add_parser('view',help='show day/week resource occupancy without modifying the source');v.add_argument('--date',required=True);v.add_argument('--span',choices=('day','week'),default='day');v.add_argument('--format',choices=('json','html'),default='json')
    c=cmd.add_parser('check',help='check candidate occupancy of all named resources, without reserving them');c.add_argument('--start',required=True);c.add_argument('--end',required=True)
    for name in ('start','end'): c.add_argument('--'+name+'-fold',type=int,choices=(0,1))
    for a in (one,v,c): a.add_argument('--zone',required=True,help='IANA zone key, e.g. Europe/Berlin')
    for a in (v,c): a.add_argument('journal',type=Path);a.add_argument('--lua',help='path to the local Workshop Lua runtime');a.add_argument('--resource',action='append',default=[],required=a==c)
    a=p.parse_args(argv)
    if a.zone in ('localtime', 'posixrules') or a.zone.startswith(('right/', 'posix/')):
        raise ValueError('select a named civil IANA time zone, not a system time-zone file')
    z=ZoneInfo(a.zone)
    if a.op=='resolve':
        minute=resolve(a.local,z,a.fold);result={'zone':z.key,'local':displayed(minute,z),'utc_minute':minute,'utc':displayed(minute,timezone.utc)}
    elif a.op=='view':
        result=view(a.journal,a.date,a.span,z,a.resource,a.lua)
        if a.format=='html':print(as_html(result));return
    else:
        start,end=resolve(a.start,z,a.start_fold),resolve(a.end,z,a.end_fold)
        data=select(a.journal,start,end,a.resource,a.lua)
        result=dict(segment(start,end,z),zone=z.key,source_revision=data['revision'],unbooked=not data['slots'],resources=sorted(a.resource),
                    conflicts=[dict(segment(max(start,s['start_min']),min(end,s['end_min']),z),id=s['id'],resources=s['resources']) for s in data['slots']])
    print(json.dumps(result,ensure_ascii=False,indent=2))


if __name__=='__main__':
    try: main()
    except (ValueError,ZoneInfoNotFoundError,OSError,subprocess.TimeoutExpired) as e:
        print(f'Workshop calendar: {e}',file=sys.stderr);sys.exit(2)
