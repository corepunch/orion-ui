# Older goods documents with missing posting amounts

If an older, normally priced purchase or sale has a quantity and unit price but
no stored amount for its posting rule, the journal refuses **Post**. It does not
write a zero posting, recompute tax from today's rules, erase earlier entries,
or mark a draft as posted. Keep the original file, export a recovery copy and
reconcile the amounts with the original invoice before correcting the document.
A zero price or quantity, or a line genuinely rounding below one minor unit,
is a different case. Protected postings and their reversal rules are unchanged.

[Native journal rejection on a synthetic old book](../../../docs/ledger/img/import-review/legacy-goods-basis.png).
Reproduce with `python3 -B apps/ledger/tests/review_legacy_goods_desktop.py
--app /path/to/Ledger.app/Contents/MacOS/ledger --header build/generated/apps/ledger/ledger.h`.
