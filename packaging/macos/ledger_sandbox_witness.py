#!/usr/bin/env python3
"""Exercise the actual ad-hoc Ledger QA bundle on a fresh macOS CI account."""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

from bundle import LEDGER_SMOKE_ENTITLEMENTS, LEDGER_SMOKE_ID, LEDGER_SMOKE_NAME


# Independent expectations: package order/names must not be able to weaken the test.
PUBLIC = {"de-2026": "4", "gb-2026": "5", "ie-2026": "6", "mt-2026": "8"}


def verify_signature(app: Path) -> None:
    info = plistlib.loads((app / 'Contents/Info.plist').read_bytes())
    if app.name != LEDGER_SMOKE_NAME or info.get('CFBundleIdentifier') != LEDGER_SMOKE_ID:
        raise RuntimeError('Refusing to exercise an app other than the isolated Ledger QA bundle')
    subprocess.run(['/usr/bin/codesign', '--verify', '--deep', '--strict', str(app)], check=True)
    # stdout is the signed plist; diagnostic lines go to stderr.
    raw = subprocess.check_output(['/usr/bin/codesign', '--display', '--entitlements', '-', '--xml', str(app)])
    signed = plistlib.loads(raw)
    expected = plistlib.loads(LEDGER_SMOKE_ENTITLEMENTS.read_bytes())
    if signed != expected or any(value is not True for value in signed.values()):
        raise RuntimeError(f'Unexpected signed entitlements: {signed!r}')


def verify_profiles(app: Path) -> None:
    configs = app / 'Contents/Resources/share/ledger/configurations'
    rows = ET.parse(configs / 'index.xml').findall('./configurations/configuration')
    if len(rows) != len(PUBLIC) or {r.get('code'): r.get('id') for r in rows} != PUBLIC:
        raise RuntimeError('Signed application has unexpected public catalog')
    if {p.name for p in configs.iterdir()} != set(PUBLIC) | {'index.xml'}:
        raise RuntimeError('Signed profile files do not match the catalog')


def witness(app: Path, proof: Path) -> None:
    # Do not let a local automation overwrite an existing QA container. The
    # CI job owns its disposable account and a separate bundle identifier.
    if sys.platform != 'darwin' or os.environ.get('GITHUB_ACTIONS') != 'true':
        raise RuntimeError('The launch witness is only for a disposable macOS Actions runner')
    verify_signature(app)
    verify_profiles(app)
    container = Path.home() / 'Library/Containers' / LEDGER_SMOKE_ID
    if container.exists():
        raise RuntimeError(f'Expected a fresh QA container: {container}')
    proof.mkdir(parents=True, exist_ok=True)
    # Ledger must open from a foreign cwd and cannot fall back to source data.
    # A home-root empty directory is also outside the app container and has no
    # Powerbox grant. It contains only synthetic data created by this witness.
    with tempfile.TemporaryDirectory(prefix='.ledger-sandbox-witness-', dir=Path.home()) as outside:
        work = Path(outside)
        # axSettingsDirectory creates CorePunch and its ancestors. The QA
        # executable now takes an explicit fixture path and no longer creates
        # a legacy intermediate 'ledger' directory. One child per profile
        # avoids depending on implicit local startup or recursive mkdir.
        books = container / 'Data/Library/Application Support/CorePunch'
        binary = app / 'Contents/MacOS/ledger'

        def launch(profile: str, suffix: str, data: Path | None = None):
            destination = books / profile / f'{suffix}.png'
            log_path = proof / f'{suffix}.log'
            with log_path.open('w') as log:
                result = subprocess.run(
                    [str(binary), '--storage', 'local', '--config', profile, '--lang', 'en',
                     '--offscreen', '--no-assistant', '--screenshot', str(destination), '--data', str(data or books / profile)],
                    stdout=log, stderr=subprocess.STDOUT, cwd=work, timeout=100)
            return result.returncode, destination

        def verify_frame(profile, suffix):
            code, rendered = launch(profile, suffix)
            data = rendered.read_bytes() if rendered.is_file() else b''
            if code or not data.startswith(b'\x89PNG\r\n\x1a\n') or not data.endswith(b'IEND\xaeB\x60\x82'):
                raise RuntimeError(f'{profile}: no complete native frame (exit {code}); see {suffix}.log')
            shutil.copyfile(rendered, proof / rendered.name)

        for profile in PUBLIC:
            verify_frame(profile, profile)
            book = books / profile / 'infobase.xml'
            if not ET.parse(book).findall('./documents/document'):
                raise RuntimeError(f'{profile}: did not persist the signed synthetic example')
            saved = book.read_bytes()
            verify_frame(profile, profile + '-reopened')
            if book.read_bytes() != saved:
                raise RuntimeError(f'{profile}: opening the saved book changed its contents')
            print(f'{profile}: signed sandbox reopened the saved book unchanged in a fresh process', flush=True)

        requested = work / 'unselected-destination'
        requested.mkdir()
        code, rendered = launch('de-2026', 'outside-container-denied', requested)
        if code != 1 or rendered.exists() or any(requested.iterdir()):
            raise RuntimeError('Ungranted external book path did not fail without leaving files')
        print('Ungranted external directory: refused without creating a book or backup', flush=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--app', type=Path, required=True)
    parser.add_argument('--proof', type=Path, required=True)
    args = parser.parse_args()
    witness(args.app.resolve(), args.proof.resolve())


if __name__ == '__main__':
    main()
