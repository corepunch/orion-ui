"""Portable checks of the Ledger-only QA signing and resource policy."""
from pathlib import Path
import plistlib
import shutil
import tempfile
import unittest
from unittest.mock import patch

import bundle
import ledger_sandbox_witness as witness


SOURCE = Path(__file__).resolve().parents[2] / 'apps/ledger/share'


class LedgerSandboxTest(unittest.TestCase):
    def test_only_qa_copy_drops_internal_profile(self):
        with tempfile.TemporaryDirectory() as name:
            project = Path(name)
            normal = project / 'normal'
            qa = project / 'example.app/Contents/Resources/share'
            qa.mkdir(parents=True)
            bundle.copy_app_resources(SOURCE, normal)
            bundle.copy_app_resources(SOURCE, qa / 'ledger', ledger_smoke=True)
            self.assertTrue((normal / 'configurations/ru-2026').is_dir())
            self.assertTrue((SOURCE / 'configurations/ru-2026').is_dir())
            witness.verify_profiles(project / 'example.app')

    def test_incomplete_release_profile_is_not_copied(self):
        with tempfile.TemporaryDirectory() as name:
            project = Path(name)
            source = project / 'input'
            shutil.copytree(SOURCE, source)
            (source / 'configurations/nz-2026/demo.xml').unlink()
            with self.assertRaises(bundle.subprocess.CalledProcessError):
                bundle.copy_app_resources(source, project / 'output', ledger_smoke=True)
            self.assertFalse((project / 'output').exists())

    def test_qa_signs_library_before_app_without_library_entitlements(self):
        with tempfile.TemporaryDirectory() as name:
            app = Path(name) / bundle.LEDGER_SMOKE_NAME
            lib = app / 'Contents/Frameworks/liborion.dylib'
            lib.parent.mkdir(parents=True)
            lib.touch()
            with patch.object(bundle, 'run') as command, patch.object(bundle, 'is_macho', return_value=True):
                bundle.sign_bundle(app, lib.parent, ledger_smoke=True)
            calls = [call.args[0] for call in command.call_args_list]
            self.assertEqual(len(calls), 3)
            self.assertEqual(calls[0][-1], str(lib))
            self.assertNotIn('--entitlements', calls[0])
            self.assertEqual(calls[1][-3:], ['--entitlements', str(bundle.LEDGER_SMOKE_ENTITLEMENTS), str(app)])
            self.assertNotIn('--deep', calls[1])
            self.assertEqual(calls[2], ['codesign', '--verify', '--deep', '--strict', str(app)])

    def test_minimal_explicit_entitlements(self):
        self.assertEqual(plistlib.loads(bundle.LEDGER_SMOKE_ENTITLEMENTS.read_bytes()), {
            'com.apple.security.app-sandbox': True,
            'com.apple.security.files.user-selected.read-write': True,
            'com.apple.security.network.client': True,
        })

    def test_qa_cannot_sign_existing_public_app_name(self):
        argv = ['bundle.py', '--app', 'ledger', '--source', 'ledger',
                '--bundle', 'Ledger.app', '--bundle-id', 'com.orion.ledger',
                '--binary', 'ledger', '--runtime-libs', 'lib', '--share', 'share',
                '--icon', 'icon.png', '--ledger-sandbox-smoke']
        with patch.object(bundle.sys, 'argv', argv), self.assertRaises(SystemExit) as failure:
            bundle.main()
        self.assertEqual(failure.exception.code, 2)


if __name__ == '__main__':
    unittest.main()
