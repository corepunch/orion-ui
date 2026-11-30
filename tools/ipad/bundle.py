#!/usr/bin/env python3
"""Package a standalone Orion app for iPad or iPhone, using only SDK tools."""
import argparse
import json
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import sys


def toolchain_metadata(sdk):
    version, build = subprocess.check_output(['xcodebuild', '-version'], text=True).splitlines()
    match = re.fullmatch(r'Xcode (\d+)\.(\d+)(?:\.(\d+))?', version)
    if not match or not build.startswith('Build version '):
        raise SystemExit(f'Could not read the Xcode version and build: {version}, {build}')
    major, minor, patch = (int(value or 0) for value in match.groups())
    sdk_build = subprocess.check_output(['xcrun', '--sdk', sdk, '--show-sdk-build-version'], text=True).strip()
    return {
        'BuildMachineOSBuild': subprocess.check_output(['sw_vers', '-buildVersion'], text=True).strip(),
        'DTCompiler': 'com.apple.compilers.llvm.clang.1_0',
        'DTPlatformBuild': sdk_build,
        'DTSDKBuild': sdk_build,
        'DTXcode': str(major * 100 + minor * 10 + patch),
        'DTXcodeBuild': build.removeprefix('Build version '),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('root', 'target', 'binary'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--app', choices=('imageeditor', 'penciltest', 'groove', 'winamp', 'ledger', 'comics'), required=True)
    parser.add_argument('--bundle-id', required=True)
    parser.add_argument('--sdk', choices=('iphoneos', 'iphonesimulator'), required=True)
    parser.add_argument('--sdk-version', required=True)
    parser.add_argument('--minimum', required=True)
    parser.add_argument('--build-number', default='1')
    parser.add_argument('--family', choices=('ipad', 'iphone'), default='ipad')
    args = parser.parse_args()
    root, target = args.root.resolve(), args.target.resolve()
    if target.suffix != '.app' or target == root or target in root.parents:
        raise SystemExit('Target must be a separate .app bundle')
    source = 'imageeditor' if args.app == 'penciltest' else args.app
    icon = root / 'apps' / args.app / 'share' / 'icon.png'
    if not icon.is_file():
        icon = root / 'packaging/ipad/icons' / (args.app + '.png')
    if not icon.is_file():
        raise SystemExit('Missing app icon: ' + str(icon))
    if target.exists():
        shutil.rmtree(target)
    target.mkdir(parents=True)
    (target / 'bin').mkdir()  # bin/../share paths resolve inside the bundle.
    shutil.copytree(root / 'share', target / 'share/orion')
    themes_dst = target / 'share/orion/themes'
    themes_dst.mkdir(parents=True, exist_ok=True)
    for css in (root / 'orion/themes').glob('*.css'):
        shutil.copy2(css, themes_dst / css.name)
    shutil.copytree(root / 'apps' / source / 'share', target / 'share' / source)
    if source != args.app and (root / 'apps' / source / args.app / 'share').is_dir():
        shutil.copytree(root / 'apps' / source / args.app / 'share', target / 'share' / source / args.app)
    shutil.copy2(args.binary, target / args.app)
    catalog = target.parent / 'AppIcon.xcassets'
    appicons = catalog / 'AppIcon.appiconset'
    appicons.mkdir(parents=True, exist_ok=True)
    images = []
    phone = args.family == 'iphone'
    sizes = (((20, 2), (20, 3), (29, 2), (29, 3), (40, 2), (40, 3), (60, 2), (60, 3), (1024, 1)) if phone else
             ((20, 1), (20, 2), (29, 1), (29, 2), (40, 1), (40, 2), (76, 1), (76, 2), (83.5, 2), (1024, 1)))
    for size, scale in sizes:
        pixels = int(size * scale)
        filename = f'icon-{pixels}.png'
        output = appicons / filename
        if not output.exists() or output.stat().st_mtime < icon.stat().st_mtime:
            subprocess.run(['sips', '-z', str(pixels), str(pixels), str(icon), '--out', str(output)], check=True, stdout=subprocess.DEVNULL)
        images.append({'idiom': 'ios-marketing' if size == 1024 else args.family, 'size': f'{size}x{size}', 'scale': f'{scale}x', 'filename': filename})
    (appicons / 'Contents.json').write_text(json.dumps({'images': images, 'info': {'version': 1, 'author': 'Orion'}}, indent=2))
    partial = target.parent / 'icon-info.plist'
    actool = subprocess.run(['xcrun', '--sdk', args.sdk, 'actool', str(catalog), '--compile', str(target), '--output-partial-info-plist', str(partial), '--app-icon', 'AppIcon', '--target-device', args.family, '--minimum-deployment-target', args.minimum, '--platform', args.sdk, '--output-format', 'human-readable-text'], capture_output=True, text=True)
    if actool.returncode:
        sys.stderr.write(actool.stdout + actool.stderr)
        sys.exit(actool.returncode)
    info = plistlib.loads(partial.read_bytes())
    info.update(toolchain_metadata(args.sdk))
    info.update({
        'CFBundleIdentifier': args.bundle_id,
        'CFBundleExecutable': args.app,
        'CFBundleName': args.app,
        'CFBundleDisplayName': {'penciltest': 'PencilTest', 'imageeditor': 'Image Editor', 'groove': 'Jamsheet', 'winamp': 'Winamp', 'ledger': 'Ledger', 'comics': 'Comics'}[args.app],
        'CFBundleDevelopmentRegion': 'en',
        'CFBundleInfoDictionaryVersion': '6.0',
        'CFBundlePackageType': 'APPL',
        'CFBundleShortVersionString': '1.0',
        'CFBundleVersion': args.build_number,
        'UIDeviceFamily': [1] if phone else [2],
        'MinimumOSVersion': args.minimum,
        'CFBundleSupportedPlatforms': ['iPhoneOS' if args.sdk == 'iphoneos' else 'iPhoneSimulator'],
        'DTPlatformName': args.sdk,
        'DTPlatformVersion': args.sdk_version,
        'DTSDKName': args.sdk + args.sdk_version,
        'LSRequiresIPhoneOS': True,
        'UIRequiredDeviceCapabilities': ['arm64', 'opengles-3'],
        'UIFileSharingEnabled': True,
        'LSSupportsOpeningDocumentsInPlace': True,
        'UILaunchScreen': {},
        'UIRequiresFullScreen': phone,
        'UISupportedInterfaceOrientations': ['UIInterfaceOrientationPortrait'] + ([] if phone else ['UIInterfaceOrientationPortraitUpsideDown']) +
                                            ['UIInterfaceOrientationLandscapeLeft', 'UIInterfaceOrientationLandscapeRight'],
        'UIApplicationSceneManifest': {'UIApplicationSupportsMultipleScenes': False, 'UISceneConfigurations': {'UIWindowSceneSessionRoleApplication': [{'UISceneConfigurationName': 'Orion', 'UISceneDelegateClassName': 'AXSceneDelegate'}]}},
    })
    if args.app in ('groove', 'comics', 'penciltest'):
        locales = target / 'share' / source
        if source != args.app:
            locales /= args.app
        locales /= 'locale'
        info['CFBundleLocalizations'] = ['en'] + sorted(p.stem for p in locales.glob('*.xml') if p.stem != 'en')
    if args.app == 'penciltest':
        info['ITSAppUsesNonExemptEncryption'] = False
        shutil.copy2(root / 'packaging/ipad/PencilTestPrivacy.xcprivacy', target / 'PrivacyInfo.xcprivacy')
    if args.app == 'groove':
        for localization in (target / 'share/groove/locale').glob('*.lproj'):
            shutil.copytree(localization, target / localization.name)
        info['ITSAppUsesNonExemptEncryption'] = False
    if args.app == 'comics':
        cbz_type = 'com.orion.cbz'
        info['UTImportedTypeDeclarations'] = [{
            'UTTypeIdentifier': cbz_type,
            'UTTypeDescription': 'Comic Book ZIP Archive',
            'UTTypeConformsTo': ['public.data', 'public.archive'],
            'UTTypeTagSpecification': {'public.filename-extension': ['cbz'], 'public.mime-type': ['application/vnd.comicbook+zip']},
        }]
        info['CFBundleDocumentTypes'] = [{
            'CFBundleTypeName': 'Comic Book ZIP Archive',
            'CFBundleTypeRole': 'Viewer',
            'LSHandlerRank': 'Alternate',
            'LSItemContentTypes': [cbz_type],
        }]
    if phone or args.app == 'comics':
        info.update({'UIStatusBarHidden': True, 'UIViewControllerBasedStatusBarAppearance': False})
    if args.app == 'groove':
        info['NSMicrophoneUsageDescription'] = 'Record your own sounds and vocals as samples in Jamsheet songs.'
        info['NSPhotoLibraryAddUsageDescription'] = 'Save exported Jamsheet timeline videos to your photo library.'
    (target / 'Info.plist').write_bytes(plistlib.dumps(info))
    (target / 'PkgInfo').write_bytes(b'APPL????')


if __name__ == '__main__':
    main()
