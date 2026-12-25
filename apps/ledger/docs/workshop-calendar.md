# Workshop calendar: local days, weeks and resource checks

The optional operator tool reads a **single selected local Workshop journal**.
It does not send records, call a booking service or modify the journal. The
app itself has no additional runtime dependency. This CLI uses Python 3.9+
with [`zoneinfo`](https://docs.python.org/3/library/zoneinfo.html), installed IANA
time-zone data, and the same Lua 5.4+ Workshop runtime as the existing journal
operator. An unknown zone or missing time-zone data fails visibly; no network
download or fallback to the computer's current zone is attempted.

## View

```sh
python3 apps/ledger/tools/workshop_calendar.py view workshop.json \
  --zone Europe/Berlin --date 2026-10-25 --span day --resource lift --resource worker
# An offline browser-readable week, Monday through Sunday containing the date:
(umask 077; set -C; python3 apps/ledger/tools/workshop_calendar.py view workshop.json \
  --zone Europe/Berlin --date 2026-10-25 --span week --format html > week.html)
```

Each local civil day lists occupied (appointments and manual blocks) and
unbooked half-open intervals per resource. Adjacent appointments do not
conflict. **Unbooked does not mean the business is open or that a staff member
is on shift.** Cancellations and reschedules come from the authoritative
Workshop replay, not an extra calendar database. Filters must be valid and
unique. Only the selected resource identities/labels, interval, booking or
block reference, and journal revision leave the Lua process. This report
excludes VINs, complaints, customers, time sheets, wages, invoices and manual
block reasons. Resource labels may themselves be private: protect local files.

## Resolve a clock time and check without booking

```sh
python3 apps/ledger/tools/workshop_calendar.py resolve 2026-10-25T02:15 \
  --zone Europe/Berlin --fold 1
python3 apps/ledger/tools/workshop_calendar.py check workshop.json --zone Europe/Berlin \
  --start 2026-10-25T02:15+01:00 --end 2026-10-25T02:45+01:00 \
  --resource worker --resource lift
```

Both `2026-10-25T02:15+02:00` and `2026-10-25T02:15+01:00` exist in Berlin;
the latter is 60 minutes later. Specify the matching offset or the earlier
(`--fold 0`) or later (`--fold 1`) occurrence. `check` has separate
`--start-fold`/`--end-fold` options. A nonexistent spring minute is never
shifted forward, nor is an incorrect offset silently accepted. Civil day/week
bounds use real local midnights, **not** fixed 24-hour increments: Berlin's
2026 spring and autumn transitions produce 1,380- and 1,500-minute days.
A rare skipped or ambiguous local midnight causes an explicit error instead
of exporting a misleading day. See the [fold convention](https://peps.python.org/pep-0495/).

A successful check returns the observed source revision, exact absolute minutes,
and colliding booked resources (when any). It does not reserve anything, even
when all requested resources are currently unbooked. Use the existing
`order.schedule` with a current expected revision to actually book; that command
revalidates status and conflicts. The local file workflow still requires a
single writer, is not a multi-user lock, and is not a Lodge night's availability.
Working-hour/holiday policy, recurring bookings and desktop calendar editing
are not implemented here.

`python3 -B apps/ledger/tests/workshop_calendar_test.py -v` replays synthetic
bookings, a reschedule, cancellation and a cross-midnight block in real CLI
processes; it verifies projection privacy, a 30-minute non-European fold,
full spring/autumn weeks and byte-identical input after all queries/refusals.

[Actual offline WebKit rendering of the 25-hour synthetic schedule](../../../docs/ledger/img/workshop-calendar/berlin-fall-back.png).
