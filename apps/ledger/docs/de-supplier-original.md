# Received supplier original (local DE book only)

This is distinct from issuing a Ledger sales invoice. The current intake is
intentionally narrow: **one** supplier-provided UBL XML invoice for the
already-posted exact German domestic hourly consultancy type (ID 16),
same-day supply, invoice and tax point, positive values in EUR, ordinary
19% VAT, canonical supplier and customer VAT IDs/names and known due date.
The reader compares the source's exact line quantity, price, net, VAT,
gross and tax scheme to the live native journal and captured posting revision.
It refuses unsupported additional semantic blocks (credit notes, discounts,
advance offsets, ambiguous duplicate fields, non-hourly or multiple lines).
It does not certify EN16931/UBL completeness, supplier identity/authenticity,
electronic signing, tax eligibility, GoBD compliance or authority filing.
Keep the legally required originals and independent backups.

Open the posted consultancy purchase, and click **Supplier Source…**.
Select the received XML file. Verify the displayed supplier, buyer, source
invoice number (distinct from Ledger's internal EBR number), dates, monetary
values and SHA-256; review its provenance yourself. Cancelling leaves the
book untouched. Confirmation retains the selected exact bytes, captured
original identity and existing posting revision without creating or changing
any accounting entries. Identical bytes or the same supplier VAT ID/source
invoice pair cannot be attached to a second document.

On reopening the same local book, **Supplier Source…** exports the retained
bytes to a new file, rather than regenerating a document or trusting an
editable external path. Existing export paths are never replaced. The current party master is explicitly checked at intake; it is not a
reconstruction of historical identity before the receipt was attached. Changes
to party display names after retention do not change the stored source.
An existing source cannot be edited or deleted by the normal record API.
There is no invoice correction or payment allocation in this slice.
A genuine separate bookkeeping reversal may coexist with its original receipt.

## Compatibility and recovery

Ordinary local books still use generation 9; existing issued-original books
remain generation 10. Only first receipt retention advances that local book to
generation 11 and adds two dedicated append-only tables. Both are excluded
from cloud schema/manifests; cloud native support remains capped at 10 and
must refuse v11 instead of projecting away source evidence. No cloud
migration, provisioning, endpoint, API key or separate data store is used.
The local backup gate keeps the immutable source, captured posted line and
entry snapshots, linked journal and reversals. Restore cannot replace a
readable book with a pre-receipt or altered-evidence backup; recover an older
copy separately. The app validates both retained bytes and matching posting
identity before opening a local book. This detects accidental damage; it
is not authenticated cryptographic provenance.

## Reproduce

```sh
make -j2 share build/bin/test_ledger_supplier_test build/bin/ledger-fixture-check build/bin/ledger-qa
./build/bin/test_ledger_supplier_test
xvfb-run -a -s "-screen 0 1280x900x24" python3 -B apps/ledger/tests/review_supplier_original_desktop.py \
  --app build/bin/ledger-qa --checker build/bin/ledger-fixture-check \
  --header build/generated/apps/ledger/ledger.h --proof /tmp/ledger-supplier-witness
```

All fixtures are fictional: 1.500 hours × €13.37 gives €20.06 plus €3.81,
or €23.87 payable. The native test checks the actual private file version,
no-write review, byte-exact retain/export, immutable rows, duplicate refusal,
older/local-cloud reader refusal, reopening, source recovery and a corrupted
retained chunk. The hosted GUI test uses the real file picker and confirmation.
