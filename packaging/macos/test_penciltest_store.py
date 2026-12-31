"""Portable checks of PencilTest's native store packaging contract."""
from datetime import datetime, timedelta, timezone
import hashlib
import struct
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import penciltest_store as store
from penciltest_examples import EXAMPLES, stage_examples


class PencilTestStoreTest(unittest.TestCase):
    def profile(self):
        return {'Platform': ['OSX'], 'TeamIdentifier': ['TEAM'],
                'ExpirationDate': datetime.now(timezone.utc) + timedelta(days=1),
                'DeveloperCertificates': [b'certificate'], 'Entitlements': {
                    'com.apple.application-identifier': 'TEAM.' + store.IDENTIFIER,
                    'com.apple.developer.team-identifier': 'TEAM'}}

    def test_scoped_profile(self):
        profile = self.profile()
        self.assertEqual(store.entitlements(profile), {
            'com.apple.application-identifier': 'TEAM.' + store.IDENTIFIER,
            'com.apple.developer.team-identifier': 'TEAM',
            store.SANDBOX: True, 'com.apple.security.files.user-selected.read-write': True,
        })
        for override in ({'Platform': ['iOS']}, {'TeamIdentifier': ['OTHER']},
                         {'TeamIdentifier': []}, {'ProvisionedDevices': ['device']},
                         {'ProvisionsAllDevices': True},
                         {'ExpirationDate': datetime.now(timezone.utc) - timedelta(days=1)},
                         {'ExpirationDate': None}):
            with self.subTest(override=override), self.assertRaises(ValueError):
                store.entitlements(dict(profile, **override))
        for key, value in (('com.apple.application-identifier', 'TEAM.*'),
                           ('com.apple.developer.team-identifier', 'OTHER'),
                           ('com.apple.security.get-task-allow', True), ('get-task-allow', True)):
            with self.subTest(key=key), self.assertRaises(ValueError):
                store.entitlements(dict(profile, Entitlements=dict(profile['Entitlements'], **{key: value})))

    def test_distribution_identity_matches_profile(self):
        profile = self.profile()
        digest = hashlib.sha1(profile['DeveloperCertificates'][0]).hexdigest().upper()
        name = 'Apple Distribution: Developer (TEAM)'
        valid = f'  1) {digest} "{name}"\n  2) {"0" * 40} "Other"\n'
        self.assertEqual(store.signing_identity(profile, name, valid), digest)
        self.assertEqual(store.signing_identity(profile, digest.lower(), valid), digest)
        for identity in ('Other', '0' * 40, 'missing'):
            with self.assertRaises(ValueError):
                store.signing_identity(profile, identity, valid)
        with self.assertRaises(ValueError):
            store.signing_identity(profile, name, valid.replace(name + '"', name + '" CSSMERR_EXPIRED'))

    def test_mandatory_examples_verify_exact_bytes_order_and_count(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            source, staging = root / 'masters', root / 'variant'
            source.mkdir()
            for i, name in enumerate(EXAMPLES):
                (source / name).write_bytes(bytes([i + 1]) * 27)
            with patch.dict('os.environ', {'PENCILTEST_EXAMPLE_DIR': str(source)}):
                stage_examples(staging)
            examples = staging / 'examples'
            store.verify_examples(source, examples)
            (examples / 'retired.ptf').write_bytes(b'stale')
            with self.assertRaises(ValueError):
                store.verify_examples(source, examples)
            (examples / 'retired.ptf').unlink()
            (examples / EXAMPLES[0]).write_bytes(b'changed')
            with self.assertRaises(ValueError):
                store.verify_examples(source, examples)
            (examples / EXAMPLES[0]).write_bytes((source / EXAMPLES[0]).read_bytes())
            (examples / 'index.txt').write_text('\n'.join(reversed(EXAMPLES)))
            with self.assertRaises(ValueError):
                store.verify_examples(source, examples)

    def test_localizations_derived_from_actual_catalog(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            folder = root / 'share/imageeditor/penciltest/locale'
            folder.mkdir(parents=True)
            for tag in ('de', 'ru', 'zh-Hans'):
                (folder / f'{tag}.xml').write_text(f'<strings language="{tag}"/>')
            self.assertEqual(store.localizations(root), ['en', 'de', 'ru', 'zh-Hans'])
            for tag in ('en', 'de', 'ru', 'zh-Hans'):
                self.assertIn('PencilTest', (root / f'{tag}.lproj/InfoPlist.strings').read_text())
            (folder / 'bad.xml').write_text('<strings language="es"/>')
            with self.assertRaises(ValueError):
                store.localizations(root)

    def test_exact_runtime_no_other_plugins(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            libraries, selected = root / 'lib', root / 'selected'
            libraries.mkdir()
            for name in store.RUNTIME_LIBS | {'gitclient_components.dylib', 'libcommdlg.dylib'}:
                (libraries / name).write_bytes(name.encode())
            with patch.object(store.bundle, 'is_macho', side_effect=lambda path: path.is_file()):
                store.select_runtime_libs(libraries, selected)
                self.assertEqual({p.name for p in selected.iterdir()}, store.RUNTIME_LIBS)
                (libraries / 'libscript.dylib').unlink()
                with self.assertRaises(ValueError):
                    store.select_runtime_libs(libraries, root / 'missing')

    def test_runtime_rejects_external_dylib_and_arch_mismatch(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            frameworks = root / 'Frameworks'
            frameworks.mkdir()
            for name in store.RUNTIME_LIBS:
                (frameworks / name).touch()
            with patch.object(store.bundle, 'run') as run, \
                    patch.object(store.bundle, 'dependencies', return_value=['/usr/lib/libSystem.B.dylib', '@rpath/libkernel.dylib']) as deps, \
                    patch.object(store.bundle, 'load_commands', return_value=['@loader_path']):
                run.return_value.stdout = 'arm64\n'
                store.verify_runtime(root, {'arm64'})
                with self.assertRaises(ValueError):
                    store.verify_runtime(root, {'arm64', 'x86_64'})
                deps.return_value = ['/opt/homebrew/lib/liblua.dylib']
                with self.assertRaises(ValueError):
                    store.verify_runtime(root, {'arm64'})
                deps.return_value = []
                (frameworks / 'unrelated_components.dylib').touch()
                with self.assertRaises(ValueError):
                    store.verify_runtime(root, {'arm64'})

    def test_installer_sidecar_accepts_only_os_provenance(self):
        def sidecar(name):
            # AppleDouble emitted by productbuild: Finder info (id 9), empty
            # resource fork (id 2), then aligned ATTR header and an xattr.
            name = name.encode() + b'\0'
            value = b'12345678901'
            attr = 84
            entry = attr + 36
            data_start = (entry + 11 + len(name) + 3) & ~3
            total = data_start + len(value)
            result = bytearray(total)
            struct.pack_into('>II16sH', result, 0, 0x00051607, 0x00020000, b'Mac OS X', 2)
            struct.pack_into('>III', result, 26, 9, 50, total - 50)
            struct.pack_into('>III', result, 38, 2, total, 0)
            struct.pack_into('>4sIIIII', result, attr, b'ATTR', 0, total, data_start, len(value), 0)
            struct.pack_into('>H', result, attr + 34, 1)
            struct.pack_into('>IIHB', result, entry, data_start, len(value), 0, len(name))
            result[entry + 11:entry + 11 + len(name)] = name
            result[data_start:] = value
            return result
        store.verify_sidecar(sidecar('com.apple.provenance'))
        for name in ('com.apple.quarantine', 'com.apple.FinderInfo', 'user.unknown'):
            with self.assertRaises(ValueError):
                store.verify_sidecar(sidecar(name))
        with self.assertRaises(ValueError):
            store.verify_sidecar(b'bad')

    def test_quarantine_clear_and_verify(self):
        with tempfile.TemporaryDirectory() as work:
            app = Path(work) / 'PencilTest.app'
            app.mkdir()
            with patch.object(store.bundle, 'run') as run:
                run.return_value.stdout = ''
                store.clear_xattrs(app)
                self.assertEqual(run.call_args_list[0].args[0], ['xattr', '-cr', str(app)])
                run.return_value.stdout = 'file: com.apple.provenance'
                store.verify_xattrs(app)
                run.return_value.stdout = 'file: com.apple.quarantine'
                with self.assertRaises(ValueError):
                    store.verify_xattrs(app)


if __name__ == '__main__':
    unittest.main()
