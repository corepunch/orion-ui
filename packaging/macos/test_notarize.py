#!/usr/bin/env python3
"""Offline checks for native macOS signing and notarization."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import notarize


class NativeNotarizationTest(unittest.TestCase):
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
