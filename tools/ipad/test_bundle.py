#!/usr/bin/env python3
"""Fast bundle metadata and catalog checks; image tools are mocked."""
import hashlib
import json
import os
from pathlib import Path
import plistlib
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import bundle
from penciltest_examples import EXAMPLES
from comics_book import NAME as COMICS_BOOK


class BundleTests(unittest.TestCase):
    def run_bundle(self, directory, sdk, family, app='groove'):
        root = directory / 'fixture'
        for name in ('share/fonts/font.ttf', 'orion/themes/base.css', 'orion/themes/porcelain.css',
                     'apps/groove/share/icon.png', 'apps/groove/share/locale/ru.xml',
                     'apps/groove/share/locale/ru.lproj/InfoPlist.strings',
                     'packaging/ipad/GrooveTVPrivacy.xcprivacy'):
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.touch()
        privacy = root / 'packaging/ipad/GrooveTVPrivacy.xcprivacy'
        privacy.write_bytes((Path(__file__).resolve().parents[2] /
                             'packaging/ipad/GrooveTVPrivacy.xcprivacy').read_bytes())
        if app == 'penciltest':
            for name in ('apps/imageeditor/share/icon.png', 'packaging/ipad/icons/penciltest.png',
                         'apps/imageeditor/penciltest/share/locale/ru.xml'):
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            privacy = root / 'packaging/ipad/PencilTestPrivacy.xcprivacy'
            privacy.parent.mkdir(parents=True, exist_ok=True)
            privacy.write_bytes((Path(__file__).resolve().parents[2] /
                                 'packaging/ipad/PencilTestPrivacy.xcprivacy').read_bytes())
        if app == 'comics':
            icon = root / 'apps/comics/share/icon.png'
            icon.parent.mkdir(parents=True, exist_ok=True)
            icon.touch()
            manifest = root / 'apps/comics/art/fog-comic/source-manifest.json'
            manifest.parent.mkdir(parents=True, exist_ok=True)
            data = b'published Comics book'
            manifest.write_text(json.dumps({'published_book': {'name': COMICS_BOOK,
                'bytes': len(data), 'sha256': hashlib.sha256(data).hexdigest()}}))
        target = directory / (app + '.app')
        binary = directory / 'Jamsheet'
        binary.write_bytes(b'fake executable')
        platform = {'iphoneos': 'iPhoneOS', 'iphonesimulator': 'iPhoneSimulator',
                    'appletvos': 'AppleTVOS', 'appletvsimulator': 'AppleTVSimulator'}[sdk]
        metadata = {
            'BuildMachineOSBuild': 'MACBUILD', 'DTCompiler': 'clang',
            'DTPlatformBuild': 'SDKBUILD', 'DTSDKBuild': 'SDKBUILD',
            'DTPlatformName': sdk, 'DTPlatformVersion': '17.2',
            'DTSDKName': sdk + '17.2', 'CFBundleSupportedPlatforms': [platform],
        }
        commands = []

        def fake_run(command, **_kwargs):
            commands.append(command)
            if 'actool' in command:
                partial = Path(command[command.index('--output-partial-info-plist') + 1])
                partial.write_bytes(plistlib.dumps({}))
            else:
                output = Path(command[command.index('--out') + 1])
                output.parent.mkdir(parents=True, exist_ok=True)
                output.write_bytes(b'png')
            return subprocess.CompletedProcess(command, 0, '', '')

        argv = ['bundle.py', '--root', str(root), '--target', str(target), '--binary', str(binary),
                '--app', app, '--bundle-id', 'com.orion.' + app, '--sdk', sdk,
                '--sdk-version', '17.2', '--minimum', '16.0', '--family', family]
        if family == 'ipad':
            argv += ['--version', '1.0.1', '--build-number', '9']
        with patch.object(sys, 'argv', argv), patch.object(bundle, 'toolchain_metadata', return_value=metadata), \
                patch('bundle.subprocess.run', side_effect=fake_run):
            bundle.main()
        for name in ('base.css', 'porcelain.css'):
            self.assertTrue((target / 'bin/../share/orion/themes' / name).is_file())
        if app == 'groove':
            self.assertTrue((target / 'ru.lproj/InfoPlist.strings').is_file())
        return target, commands

    def test_penciltest_optional_example_pack(self):
        with tempfile.TemporaryDirectory(prefix='orion penciltest bundle ') as temp:
            root = Path(temp)
            pack = root / 'External Pack'
            pack.mkdir()
            for name in EXAMPLES:
                (pack / name).write_bytes(name.encode())
            with patch.dict(os.environ, {'PENCILTEST_EXAMPLE_DIR': str(pack)}):
                target, _ = self.run_bundle(root, 'iphonesimulator', 'ipad', 'penciltest')
            examples = target / 'share/imageeditor/penciltest/examples'
            self.assertEqual((examples / 'index.txt').read_text().splitlines(), list(EXAMPLES))
            for name in EXAMPLES:
                self.assertEqual((examples / name).read_bytes(), (pack / name).read_bytes())
            with patch.dict(os.environ, {'PENCILTEST_EXAMPLE_DIR': ''}):
                target, _ = self.run_bundle(root, 'iphonesimulator', 'ipad', 'penciltest')
            self.assertEqual((examples / 'index.txt').read_text(), '')
            self.assertEqual(list(examples.glob('*.ptf')), [])

    def test_comics_requires_exact_external_release_book(self):
        with tempfile.TemporaryDirectory(prefix='orion comics bundle ') as temp:
            root = Path(temp)
            pack = root / 'External Books'
            pack.mkdir()
            book = pack / COMICS_BOOK
            book.write_bytes(b'published Comics book')
            target = root / 'comics.app'
            target.mkdir()
            old = target / 'keep.txt'
            old.write_text('leave intact until validated')
            with patch.dict(os.environ, {'COMICS_BOOK_DIR': ''}):
                with self.assertRaisesRegex(SystemExit, 'Set COMICS_BOOK_DIR'):
                    self.run_bundle(root, 'iphonesimulator', 'ipad', 'comics')
                self.assertTrue(old.is_file())
            with patch.dict(os.environ, {'COMICS_BOOK_DIR': str(pack)}):
                target, _ = self.run_bundle(root, 'iphonesimulator', 'ipad', 'comics')
                staged = target / 'share/comics/books' / COMICS_BOOK
                self.assertEqual(staged.read_bytes(), book.read_bytes())
                book.write_bytes(b'corrupt candidate')
                with self.assertRaisesRegex(SystemExit, 'does not match'):
                    self.run_bundle(root, 'iphonesimulator', 'ipad', 'comics')
                self.assertEqual(staged.read_bytes(), b'published Comics book')

    def test_tvos_bundle_has_tv_metadata_locales_and_brand_catalog(self):
        with tempfile.TemporaryDirectory(prefix='orion tv bundle ') as temp:
            target, commands = self.run_bundle(Path(temp), 'appletvsimulator', 'tv')
            info = plistlib.loads((target / 'Info.plist').read_bytes())
            self.assertEqual(info['UIDeviceFamily'], [3])
            self.assertEqual(info['CFBundleSupportedPlatforms'], ['AppleTVSimulator'])
            self.assertEqual(info['DTSDKName'], 'appletvsimulator17.2')
            self.assertEqual(info['MinimumOSVersion'], '16.0')
            self.assertNotIn('UIFileSharingEnabled', info)
            self.assertNotIn('LSSupportsOpeningDocumentsInPlace', info)
            self.assertNotIn('NSMicrophoneUsageDescription', info)
            self.assertNotIn('NSPhotoLibraryAddUsageDescription', info)
            self.assertIs(info['ITSAppUsesNonExemptEncryption'], False)
            privacy = plistlib.loads((target / 'PrivacyInfo.xcprivacy').read_bytes())
            self.assertIs(privacy['NSPrivacyTracking'], False)
            self.assertEqual(privacy['NSPrivacyCollectedDataTypes'], [])
            self.assertEqual({entry['NSPrivacyAccessedAPIType']: entry['NSPrivacyAccessedAPITypeReasons']
                              for entry in privacy['NSPrivacyAccessedAPITypes']}, {
                'NSPrivacyAccessedAPICategoryFileTimestamp': ['C617.1'],
                'NSPrivacyAccessedAPICategoryUserDefaults': ['CA92.1'],
            })
            self.assertEqual(info['TVTopShelfImage'], {
                'TVTopShelfPrimaryImage': 'Top Shelf Image',
                'TVTopShelfPrimaryImageWide': 'Top Shelf Image Wide'})
            self.assertEqual(info['CFBundleLocalizations'], ['en'] + sorted(
                path.stem for path in (target / 'share/groove/locale').glob('*.xml') if path.stem != 'en'))
            self.assertTrue(any(path.suffix == '.lproj' for path in target.iterdir()))
            catalog = Path(temp) / 'Assets.tv.xcassets'
            self.assertFalse((Path(temp) / 'AppIcon.xcassets').exists())
            brand = catalog / 'App Icon & Top Shelf Image.brandassets'
            contents = json.loads((brand / 'Contents.json').read_text())
            self.assertEqual(contents['info']['author'], 'Orion')
            self.assertEqual({entry['role'] for entry in contents['assets']},
                             {'primary-app-icon', 'top-shelf-image', 'top-shelf-image-wide'})
            for entry in contents['assets']:
                asset = brand / entry['filename']
                if entry['filename'].endswith('.imagestack'):
                    stack = json.loads((asset / 'Contents.json').read_text())
                    sets = [asset / layer['filename'] / 'Content.imageset' for layer in stack['layers']]
                    self.assertEqual(len(sets), 2)
                else:
                    sets = [asset]
                for image_set in sets:
                    images = json.loads((image_set / 'Contents.json').read_text())['images']
                    scales = ['1x'] if entry['size'] == '1280x768' else ['1x', '2x']
                    self.assertEqual([image['scale'] for image in images], scales)
                    for image in images:
                        self.assertTrue((image_set / image['filename']).is_file())
            actool = next(command for command in commands if 'actool' in command)
            self.assertIn('--platform', actool)
            self.assertEqual(actool[actool.index('--platform') + 1], 'appletvsimulator')
            self.assertEqual(actool[actool.index('--target-device') + 1], 'tv')
            self.assertEqual(actool[actool.index('--app-icon') + 1], 'App Icon & Top Shelf Image')
            self.assertTrue(any('--padToHeightWidth' in command for command in commands))

    def test_ios_ipad_bundle_keeps_icon_locales_privacy_and_share_url(self):
        with tempfile.TemporaryDirectory(prefix='orion ios bundle ') as temp, \
                patch.dict(os.environ, {'GROOVE_SHARE_BASE_URL': 'https://share.example'}):
            target, commands = self.run_bundle(Path(temp), 'iphoneos', 'ipad')
            info = plistlib.loads((target / 'Info.plist').read_bytes())
            self.assertEqual(info['CFBundleShortVersionString'], '1.0.1')
            self.assertEqual(info['CFBundleVersion'], '9')
            self.assertEqual(info['UIDeviceFamily'], [2])
            self.assertEqual(info['CFBundleSupportedPlatforms'], ['iPhoneOS'])
            self.assertEqual(info['GrooveShareBaseURL'], 'https://share.example')
            self.assertTrue(info['NSMicrophoneUsageDescription'])
            self.assertTrue(info['NSPhotoLibraryAddUsageDescription'])
            self.assertTrue(info['UIFileSharingEnabled'])
            self.assertFalse((target / 'PrivacyInfo.xcprivacy').exists())
            self.assertEqual(info['CFBundleLocalizations'], ['en'] + sorted(
                path.stem for path in (target / 'share/groove/locale').glob('*.xml') if path.stem != 'en'))
            self.assertTrue((Path(temp) / 'AppIcon.xcassets/AppIcon.appiconset/Contents.json').is_file())
            self.assertFalse((Path(temp) / 'Assets.tv.xcassets').exists())
            actool = next(command for command in commands if 'actool' in command)
            self.assertEqual(actool[actool.index('--target-device') + 1], 'ipad')
            self.assertEqual(actool[actool.index('--app-icon') + 1], 'AppIcon')

    def test_sdk_and_optional_toolchain_metadata_have_platform_build_fields(self):
        with tempfile.TemporaryDirectory(prefix='orion sdk metadata ') as temp:
            contents = Path(temp) / 'Contents'
            platform = contents / 'Developer/Platforms/AppleTVOS.platform'
            sdk_path = platform / 'Developer/SDKs/AppleTVOS17.2.sdk'
            sdk_path.mkdir(parents=True)
            (contents / 'version.plist').write_bytes(plistlib.dumps({
                'CFBundleShortVersionString': '17.2.1', 'ProductBuildVersion': '17B42'}))
            (sdk_path / 'SDKSettings.plist').write_bytes(plistlib.dumps({
                'Version': '17.2', 'CanonicalName': 'appletvos17.2',
                'DefaultProperties': {'PLATFORM_NAME': 'appletvos', 'DEFAULT_COMPILER': 'clang'}}))

            def output(command, text=True):
                if command[-1] == '--show-sdk-platform-path': return str(platform)
                if command[-1] == '--show-sdk-path': return str(sdk_path)
                if command[-1] == '--show-sdk-build-version': return 'SDKBUILD'
                if command == ['sw_vers', '-buildVersion']: return 'MACBUILD'
                self.fail(f'unexpected metadata command: {command}')

            with patch('bundle.subprocess.check_output', side_effect=output):
                metadata = bundle.toolchain_metadata('appletvos')
            self.assertEqual(metadata['CFBundleSupportedPlatforms'], ['AppleTVOS'])
            self.assertEqual(metadata['DTPlatformBuild'], 'SDKBUILD')
            self.assertEqual(metadata['DTSDKBuild'], 'SDKBUILD')
            self.assertEqual(metadata['DTXcode'], '1721')
            self.assertEqual(metadata['DTXcodeBuild'], '17B42')
            (contents / 'version.plist').unlink()
            with patch('bundle.subprocess.check_output', side_effect=output):
                sdk_only = bundle.toolchain_metadata('appletvos')
            self.assertEqual(sdk_only['DTSDKBuild'], 'SDKBUILD')
            self.assertNotIn('DTXcodeBuild', sdk_only)


if __name__ == '__main__':
    unittest.main()
