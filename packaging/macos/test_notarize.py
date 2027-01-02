#!/usr/bin/env python3
"""Offline checks for native macOS signing and notarization."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import notarize


class NativeNotarizationTest(unittest.TestCase):
    def test_ledger_verifies_catalog_and_exact_public_routing(self):
        with tempfile.TemporaryDirectory() as work:
            app = Path(work) / 'Ledger.app'
            resources = app / 'Contents/Resources/share/ledger'
            configs = resources / 'configurations'
            configs.mkdir(parents=True)
            rows = []
            for name, i in [('de-2026', 4), ('gb-2026', 5), ('ie-2026', 6), ('mt-2026', 8)]:
                (configs / name).mkdir()
                rows.append(f'<configuration code="{name}" id="{i}"/>')
            (configs / 'index.xml').write_text('<catalog><configurations>' + ''.join(rows) +
                                               '</configurations></catalog>')
            with self.assertRaisesRegex(SystemExit, 'Missing Ledger cloud'):
                notarize.verify_ledger_resources(app)
            route = resources / 'appwrite-v5.json'
            route.write_text(json.dumps(notarize.r1_route(), separators=(',', ':')) + '\n')
            notarize.verify_ledger_resources(app)
            (configs / 'ru-2026').mkdir()
            with self.assertRaisesRegex(RuntimeError, 'profile files'):
                notarize.verify_ledger_resources(app)
            (configs / 'ru-2026').rmdir()
            (resources / '.env').touch()
            with self.assertRaisesRegex(SystemExit, 'Private configuration'):
                notarize.verify_ledger_resources(app)
            route.write_text('{"enabled":false}')
            with self.assertRaisesRegex(SystemExit, 'Unexpected Ledger cloud'):
                notarize.verify_ledger_resources(app)

    def test_ledger_resource_check_does_not_apply_to_other_apps(self):
        with tempfile.TemporaryDirectory() as work:
            app = Path(work) / 'Git Client.app'
            contents = app / 'Contents'
            contents.mkdir(parents=True)
            with (contents / 'Info.plist').open('wb') as stream:
                import plistlib
                plistlib.dump({'CFBundleIdentifier': 'com.orion.gitclient',
                               'CFBundleExecutable': 'gitclient',
                               'CFBundleShortVersionString': '1.0'}, stream)
            with patch.object(notarize, 'command', return_value='arm64') as command:
                notarize.read_bundle(app, 'gitclient', '1.0')
            self.assertEqual(command.call_count, 2)

    def test_signs_nested_code_before_containers_and_root(self):
        with tempfile.TemporaryDirectory() as work:
            app = Path(work) / 'Example.app'
            plugin = app / 'Contents' / 'PlugIns' / 'export.bundle'
            binary = plugin / 'Contents' / 'MacOS' / 'export'
            binary.parent.mkdir(parents=True)
            binary.write_bytes(bytes.fromhex('cffaedfe'))
            commands = []
            with patch.object(notarize, 'command', side_effect=lambda *args, **kw: commands.append(args)):
                notarize.sign_bundle(app, 'identity')
            signs = [args[-1] for args in commands if '--sign' in args]
            self.assertEqual(signs, [str(binary), str(plugin), str(app)])
            self.assertTrue(all('--timestamp' in args and 'runtime' in args
                                for args in commands if '--sign' in args))

    def test_cloud_archive_hardens_pack_worker_before_scener(self):
        with tempfile.TemporaryDirectory() as work:
            app = Path(work) / 'Scener.app'
            worker = app / 'Contents/MacOS/scener-pack'
            worker.parent.mkdir(parents=True)
            worker.write_bytes(bytes.fromhex('cffaedfe'))
            with patch.object(notarize, 'command') as command:
                notarize.sign_bundle(app, '-')
            signs = [call.args for call in command.call_args_list if '--sign' in call.args]
            self.assertEqual([cmd[-1] for cmd in signs], [str(worker), str(app)])
            self.assertTrue(all('runtime' in cmd and '--timestamp=none' in cmd for cmd in signs))

    def test_cloud_export_retries_only_pending_status(self):
        pending = notarize.subprocess.CompletedProcess([], 1, '', 'Processing and not ready for distribution')
        done = notarize.subprocess.CompletedProcess([], 0, '', '')
        with patch.object(notarize.subprocess, 'run', side_effect=[pending, done]), \
             patch.object(notarize.time, 'sleep') as sleep:
            notarize.notarized_export(Path('scener.xcarchive'), Path('out'))
            sleep.assert_called_once_with(20)
        rejected = notarize.subprocess.CompletedProcess([], 1, '', 'Rejected')
        with patch.object(notarize.subprocess, 'run', return_value=rejected), self.assertRaisesRegex(SystemExit, 'Rejected'):
            notarize.notarized_export(Path('scener.xcarchive'), Path('out'))

    def test_wait_retries_pending_and_rejects_failure(self):
        with patch.object(notarize, 'notary_info', side_effect=[{'status': 'In Progress'}, {'status': 'Accepted'}]), \
             patch.object(notarize.time, 'sleep') as sleep:
            notarize.wait_for_notary('id', 'profile')
            sleep.assert_called_once_with(20)
        with patch.object(notarize, 'notary_info', return_value={'status': 'Invalid'}):
            with self.assertRaisesRegex(SystemExit, 'Invalid'):
                notarize.wait_for_notary('id', 'profile')

    def test_resumes_submission_without_signing_or_submitting_again(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            handoff, output = root / 'handoff', root / 'output'
            handoff.mkdir(); output.mkdir()
            app = root / 'state' / 'gitclient' / 'Git Client.app'
            app.mkdir(parents=True)
            (app.parent / 'submission.json').write_text(json.dumps({'id': 'existing'}))
            calls = []
            def fake_command(*args, **kwargs):
                calls.append(args)
                if args[:3] == ('ditto', '-c', '-k'):
                    Path(args[-1]).write_bytes(b'zip')
            with patch.object(notarize, 'ZIP_NAMES', {'gitclient': 'gitclient.zip'}), \
                 patch.object(notarize, 'command', side_effect=fake_command), \
                 patch.object(notarize, 'wait_for_notary') as wait, \
                 patch.object(notarize, 'verify_app'):
                notarize.native_sign(root / 'state', handoff, output, '1.0', 'team', 'identity', 'profile')
            wait.assert_called_once_with('existing', 'profile')
            self.assertEqual((output / 'gitclient.zip').read_bytes(), b'zip')
            self.assertFalse(any('submit' in args or 'codesign' in args for args in calls))

    def test_draft_guards_reject_public_release(self):
        with self.assertRaises(SystemExit):
            notarize.require_draft({'isDraft': False}, {'version': '1.0'})


if __name__ == '__main__':
    unittest.main()
