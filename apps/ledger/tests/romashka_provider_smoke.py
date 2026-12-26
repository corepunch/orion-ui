"""Bounded native integration using only the shipped Romashka example.

No network provider, credentials, generated workload, or user books. The
native fixture checker exercises the same local XML and in-memory provider
save/open APIs, with a separate typed-XML oracle and fresh processes.
"""
import argparse
from datetime import datetime, timedelta, timezone
from decimal import Decimal
from pathlib import Path
import subprocess
import sys
import tempfile

LEDGER = Path(__file__).resolve().parents[1]
ROOT = LEDGER.parents[1]
sys.path.insert(0, str(LEDGER / "appwrite"))
from provision import synthetic_fixture_v8
from reference_client import model, parse_xml

CONFIG = "ru-2026"
EXPECTED = {
    "documents": 16, "counterparties": 5, "products": 7, "entries": 58,
    "debit_minor": 703666400, "credit_minor": 703666400,
}


def run(checker, action, path, home):
    # Only the four explicitly offline native checker paths; never inherit
    # credentials, or allow the cloud create/open modes used by live QA.
    assert action in ("--cloud-fixture", "--cloud-memory-example", "--cloud-readback", "--offline-recover")
    result = subprocess.run([str(checker), action, CONFIG, str(path)], cwd=ROOT,
                            env={"PATH": "/no-external-programs", "HOME": str(home), "LANG": "C"},
                            capture_output=True, text=True, timeout=60)
    if result.returncode:
        raise RuntimeError(f"Native Romashka {action} failed ({result.returncode}):\n{result.stderr[-2000:]}")
    name, *fields = result.stdout.strip().split()
    assert name == CONFIG and dict((k, int(v)) for k, v in (f.split("=") for f in fields)) == EXPECTED, result.stdout
    return result.stdout.strip()


def check(checker):
    source = LEDGER / "share/configurations" / CONFIG / "demo.xml"
    source_bytes = source.read_bytes()
    schema = model()
    with tempfile.TemporaryDirectory(prefix="ledger-romashka-smoke-") as temp:
        home = Path(temp)
        local, memory = home / "local.xml", home / "memory.xml"
        start = datetime.now(timezone.utc) - timedelta(seconds=2)
        summary = run(checker, "--cloud-fixture", local, home)
        assert run(checker, "--cloud-memory-example", memory, home) == summary
        before = local.read_bytes(), memory.read_bytes()
        assert run(checker, "--cloud-readback", memory, home) == summary
        assert run(checker, "--offline-recover", local, home) == summary
        assert before == (local.read_bytes(), memory.read_bytes()), "Read-only reopen changed persisted XML"
        # The local format is newer than the v8 provider, and its reviewed
        # projection must reject any nonempty unsupported local bank fields.
        local_snapshot = parse_xml(synthetic_fixture_v8(before[0]), schema)
        memory_snapshot = parse_xml(before[1], schema)
        end = datetime.now(timezone.utc) + timedelta(seconds=2)
        for meta, rows in (local_snapshot, memory_snapshot):
            assert rows["organizations"][0]["name"] == 'ООО "Ромашка"'
            assert len(rows["documents"]) == EXPECTED["documents"] and sum(r["posted"] for r in rows["documents"]) == 15
            assert len(rows["entries"]) == EXPECTED["entries"] and len(rows["revision_entries"]) == 58
            assert len(rows["posting_revisions"]) == 15 and sum(map(len, rows.values())) == 192
            # Independent minor-unit sum of retained journal amounts; the
            # native report above separately verifies debit/credit totals.
            assert sum(Decimal(str(r["amount"])) * 100 for r in rows["entries"]) == EXPECTED["debit_minor"]
            for row in rows["posting_revisions"] + rows["period_closures"]:
                # Separate real postings need not occur in the same second.
                stamp = datetime.fromisoformat(row.pop("recorded_utc").replace("Z", "+00:00"))
                assert start <= stamp <= end
        assert local_snapshot == memory_snapshot, "Local and memory-provider native rows differ"
        assert source_bytes == source.read_bytes(), "Bundled example changed"
        # The explicitly local XML provider may create its normal empty lock.
        # The in-memory provider must not create another local book or lock.
        local_lock = home / "local.xml.lock"
        assert set(home.iterdir()) <= {local, memory, local_lock}, "Unexpected local storage or temporary export"
        if local_lock.exists():
            assert local_lock.stat().st_size == 0
        print(f"{summary}; 192 typed rows and captured revisions equal; read-only reopen and offline recovery preserved bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--checker", type=Path, required=True)
    check(parser.parse_args().checker.resolve())
