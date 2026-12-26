# Local 2027 service and bank stress workloads

The four additional country profiles now have a separate, deterministic,
synthetic workload, so the existing RU/DE large-book test (which includes
payroll and period close) does not pretend those unsupported modules work in
other countries. No original user books, issued originals, live VAT
registration services or banks are involved. The fixtures build on the
restricted 2027 domestic standard-rate service flows and local bank allocation
flows documented in the country workflow matrix. Ireland's separately
classified food-service workflow is not part of this bank allocation test; its
own native rate-change tests remain independent.

Run from the repository root with its usual native build dependencies:

```sh
make build/bin/ledger-fixture-check build/bin/ledger-run
python3 -IB apps/ledger/tools/check_country_workloads.py --documents 100
python3 -IB apps/ledger/tools/check_country_workloads.py --documents 10000 --country gb-2026
```

Omit `--country` to exercise all four. `--documents` counts all actual posted
invoice and payment records, and must be a multiple of four. Each group consists
of one standard-rate sale of 100.00 local currency, one purchase of 100.00,
one explicitly allocated partial customer receipt of 50.00 and one explicitly
allocated supplier payment of exactly the full gross. The posted amounts and
accounts are checked against independent integer-cent expectations for each
country, including native original revision/entry/line and bank allocation
snapshots. A synthetically modified non-test identity must be refused without changing its bytes. The read-only native tax and aging recipes run after a fresh load,
with the aging cutoff both before and after the payments, then repeat in a
second process and require identical results and unchanged persisted book bytes.

The output records per-engine CPU time for invoice posting, payment posting,
settlement and save, plus total wall time including independent persisted-book
and fresh-process report checks. This is a local synthetic performance and
accounting regression test, not a certification of statutory or production
provider completeness; scaling results must not be extrapolated from a small
sample. The standard `ledger-large-test` target includes a 1,000-document smoke
for each new profile, leaving its RU/DE 10k run unchanged. Large runs may be
slow because native posting retains and checks history; use `--timeout` to
adjust the per-process limit rather than silently dropping any test phase.
