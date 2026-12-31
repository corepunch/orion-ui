#!/usr/bin/env python3
"""Package a standalone Orion app for iPad, iPhone or Apple TV, using only SDK tools."""
import argparse
import json
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from penciltest_examples import stage_examples
from comics_book import configured_book, stage_book


def toolchain_metadata(sdk):
    platform_path = Path(subprocess.check_output(
        ['xcrun', '--sdk', sdk, '--show-sdk-platform-path'], text=True).strip())
    sdk_path = Path(subprocess.check_output(['xcrun', '--sdk', sdk, '--show-sdk-path'], text=True).strip())
    sdk_settings = plistlib.loads((sdk_path / 'SDKSettings.plist').read_bytes())
    sdk_build = subprocess.check_output(['xcrun', '--sdk', sdk, '--show-sdk-build-version'], text=True).strip()
    version = sdk_settings['Version']
    toolchain_path = platform_path.parents[2] / 'version.plist'
    toolchain = plistlib.loads(toolchain_path.read_bytes()) if toolchain_path.is_file() else {}
    platform_name = sdk_settings['DefaultProperties']['PLATFORM_NAME']
    if platform_path.name == 'iPhoneOS.platform':
        supported_platform = 'iPhoneOS'
    elif platform_path.name == 'iPhoneSimulator.platform':
        supported_platform = 'iPhoneSimulator'
    elif platform_path.name == 'AppleTVOS.platform':
        supported_platform = 'AppleTVOS'
    elif platform_path.name == 'AppleTVSimulator.platform':
        supported_platform = 'AppleTVSimulator'
    else:
        raise SystemExit(f'Unsupported SDK platform: {platform_path.name}')
    metadata = {
        'BuildMachineOSBuild': subprocess.check_output(['sw_vers', '-buildVersion'], text=True).strip(),
        'DTCompiler': sdk_settings['DefaultProperties']['DEFAULT_COMPILER'],
        'DTPlatformBuild': sdk_build,
        'DTSDKBuild': sdk_build,
        'DTPlatformName': platform_name,
        'DTPlatformVersion': version,
        'DTSDKName': sdk_settings['CanonicalName'],
        'CFBundleSupportedPlatforms': [supported_platform],
    }
    toolchain_version = toolchain.get('CFBundleShortVersionString')
    if toolchain_version:
        version_parts = [int(part) for part in toolchain_version.split('.')]
        metadata['DTXcode'] = str(version_parts[0] * 100 + (version_parts[1] if len(version_parts) > 1 else 0) * 10 +
                                  (version_parts[2] if len(version_parts) > 2 else 0))
    if toolchain.get('ProductBuildVersion'):
        metadata['DTXcodeBuild'] = toolchain['ProductBuildVersion']
    return metadata


def tv_brand_assets(icon, catalog):
    info = {'version': 1, 'author': 'Orion'}
    catalog.mkdir(parents=True, exist_ok=True)
    write_json(catalog / 'Contents.json', {'info': info})
    brand = catalog / 'App Icon & Top Shelf Image.brandassets'
    assets = [
        ('App Icon - App Store.imagestack', '1280x768', 'primary-app-icon'),
        ('App Icon.imagestack', '400x240', 'primary-app-icon'),
        ('Top Shelf Image.imageset', '1920x720', 'top-shelf-image'),
        ('Top Shelf Image Wide.imageset', '2320x720', 'top-shelf-image-wide'),
    ]
    write_json(brand / 'Contents.json', {
        'assets': [dict(size=size, idiom='tv', filename=name, role=role) for name, size, role in assets],
        'info': info,
    })

    def render_image(target, width, height, scale, flat):
        folder = target.parent
        scaled = folder / '.scaled-icon.png'
        if not target.exists() or target.stat().st_mtime < icon.stat().st_mtime:
            if flat:
                pixel = folder / '.icon-corner.png'
                subprocess.run(['sips', '--cropToHeightWidth', '1', '1', '--cropOffset', '0', '0', str(icon),
                                '--out', str(pixel)], check=True, stdout=subprocess.DEVNULL)
                subprocess.run(['sips', '--resampleHeightWidth', str(height), str(width), str(pixel), '--out',
                                str(target)], check=True, stdout=subprocess.DEVNULL)
                pixel.unlink(missing_ok=True)
            else:
                subprocess.run(['sips', '-Z', str(int(height * scale)), str(icon), '--out', str(scaled)],
                               check=True, stdout=subprocess.DEVNULL)
                subprocess.run(['sips', '--padToHeightWidth', str(height), str(width), '--padColor', '0284F9',
                                str(scaled), '--out', str(target)], check=True, stdout=subprocess.DEVNULL)
                scaled.unlink(missing_ok=True)

    def image_set(folder, width, height, filename='icon.png', scale=0.9, flat=False, densities=(1, 2)):
        folder.mkdir(parents=True, exist_ok=True)
        images = []
        for density in densities:
            target = folder / (filename if density == 1 else f'{Path(filename).stem}@{density}x.png')
            render_image(target, width * density, height * density, scale, flat)
            images.append(dict(filename=target.name, idiom='tv', scale=f'{density}x'))
        write_json(folder / 'Contents.json', {'images': images, 'info': info})

    for name, (width, height) in (('App Icon - App Store.imagestack', (1280, 768)),
                                  ('App Icon.imagestack', (400, 240))):
        stack = brand / name
        layers = ('Front.imagestacklayer', 'Back.imagestacklayer')
        write_json(stack / 'Contents.json', {
            'layers': [dict(filename=layer) for layer in layers], 'info': info,
        })
        for layer in layers:
            write_json(stack / layer / 'Contents.json', {'info': info})
        densities = (1,) if width == 1280 else (1, 2)
        for layer in layers:
            image_set(stack / layer / 'Content.imageset', width, height, flat=layer == layers[1], densities=densities)
    for name, (width, height) in (('Top Shelf Image.imageset', (1920, 720)),
                                  ('Top Shelf Image Wide.imageset', (2320, 720))):
        image_set(brand / name, width, height, 'top-shelf.png', scale=0.82)


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    text = json.dumps(value, indent=2) + '\n'
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('root', 'target', 'binary'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--app', choices=('imageeditor', 'penciltest', 'groove', 'winamp', 'ledger', 'comics'), required=True)
    parser.add_argument('--bundle-id', required=True)
    parser.add_argument('--sdk', choices=('iphoneos', 'iphonesimulator', 'appletvos', 'appletvsimulator'), required=True)
    parser.add_argument('--sdk-version', required=True)
    parser.add_argument('--minimum', required=True)
    parser.add_argument('--version', default='1.0')
    parser.add_argument('--build-number', default='1')
    parser.add_argument('--family', choices=('ipad', 'iphone', 'tv'), default='ipad')
    args = parser.parse_args()
    tv = args.family == 'tv'
    if tv != args.sdk.startswith('appletv'):
        raise SystemExit('Use --family tv with appletvos/appletvsimulator, and iPad/iPhone with iPhoneOS SDKs')
    root, target = args.root.resolve(), args.target.resolve()
    if target.suffix != '.app' or target == root or target in root.parents:
        raise SystemExit('Target must be a separate .app bundle')
    source = 'imageeditor' if args.app == 'penciltest' else args.app
    icon = root / 'apps' / args.app / 'share' / 'icon.png'
    if not icon.is_file():
        icon = root / 'packaging/ipad/icons' / (args.app + '.png')
    if not icon.is_file():
        raise SystemExit('Missing app icon: ' + str(icon))
    if args.app == 'comics':
        try:
            configured_book(required=True, root=root)
        except (OSError, ValueError, KeyError) as error:
            raise SystemExit(str(error))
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
    if args.app == 'penciltest':
        stage_examples(target / 'share/imageeditor/penciltest')
    if args.app == 'comics':
        stage_book(target / 'share/comics', required=True, root=root)
    shutil.copy2(args.binary, target / args.app)
    phone = args.family == 'iphone'
    ipad = args.family == 'ipad'
    if tv:
        catalog = target.parent / 'Assets.tv.xcassets'
        tv_brand_assets(icon, catalog)
    else:
        catalog = target.parent / 'AppIcon.xcassets'
        appicons = catalog / 'AppIcon.appiconset'
        appicons.mkdir(parents=True, exist_ok=True)
        images = []
        sizes = (((20, 2), (20, 3), (29, 2), (29, 3), (40, 2), (40, 3), (60, 2), (60, 3), (1024, 1)) if phone else
                 ((20, 1), (20, 2), (29, 1), (29, 2), (40, 1), (40, 2), (76, 1), (76, 2), (83.5, 2), (1024, 1)))
        for size, scale in sizes:
            pixels = int(size * scale)
            filename = f'icon-{pixels}.png'
            output = appicons / filename
            if not output.exists() or output.stat().st_mtime < icon.stat().st_mtime:
                subprocess.run(['sips', '-z', str(pixels), str(pixels), str(icon), '--out', str(output)], check=True, stdout=subprocess.DEVNULL)
            images.append({'idiom': 'ios-marketing' if size == 1024 else args.family, 'size': f'{size}x{size}', 'scale': f'{scale}x', 'filename': filename})
        write_json(appicons / 'Contents.json', {'images': images, 'info': {'version': 1, 'author': 'Orion'}})
    partial = target.parent / 'icon-info.plist'
    icon_name = 'App Icon & Top Shelf Image' if tv else 'AppIcon'
    actool = subprocess.run(['xcrun', '--sdk', args.sdk, 'actool', str(catalog), '--compile', str(target), '--output-partial-info-plist', str(partial), '--app-icon', icon_name, '--target-device', args.family, '--minimum-deployment-target', args.minimum, '--platform', args.sdk, '--output-format', 'human-readable-text'], capture_output=True, text=True)
    if actool.returncode:
        sys.stderr.write(actool.stdout + actool.stderr)
        sys.exit(actool.returncode)
    info = plistlib.loads(partial.read_bytes())
    metadata = toolchain_metadata(args.sdk)
    info.update(metadata)
    info.update({
        'CFBundleIdentifier': args.bundle_id,
        'CFBundleExecutable': args.app,
        'CFBundleName': args.app,
        'CFBundleDisplayName': {'penciltest': 'PencilTest', 'imageeditor': 'Image Editor', 'groove': 'Jamsheet', 'winamp': 'Winamp', 'ledger': 'Ledger', 'comics': 'Comics'}[args.app],
        'CFBundleDevelopmentRegion': 'en',
        'CFBundleInfoDictionaryVersion': '6.0',
        'CFBundlePackageType': 'APPL',
        'CFBundleShortVersionString': args.version,
        'CFBundleVersion': args.build_number,
        'UIDeviceFamily': [1] if phone else ([2] if ipad else [3]),
        'MinimumOSVersion': args.minimum,
        'LSRequiresIPhoneOS': True,
        'UIRequiredDeviceCapabilities': ['arm64'] if tv else ['arm64', 'opengles-3'],
        'UILaunchScreen': {},
        'UIRequiresFullScreen': phone or tv,
        'UISupportedInterfaceOrientations': (['UIInterfaceOrientationLandscapeLeft', 'UIInterfaceOrientationLandscapeRight'] if tv else
                                            ['UIInterfaceOrientationPortrait'] + ([] if phone else ['UIInterfaceOrientationPortraitUpsideDown']) +
                                            ['UIInterfaceOrientationLandscapeLeft', 'UIInterfaceOrientationLandscapeRight']),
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
        if tv:
            shutil.copy2(root / 'packaging/ipad/GrooveTVPrivacy.xcprivacy', target / 'PrivacyInfo.xcprivacy')
        for localization in (target / 'share/groove/locale').glob('*.lproj'):
            shutil.copytree(localization, target / localization.name)
        info['ITSAppUsesNonExemptEncryption'] = False
        if not tv:
            info['GrooveShareBaseURL'] = os.environ.get('GROOVE_SHARE_BASE_URL', '')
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
    if args.app == 'groove' and not tv:
        info['NSMicrophoneUsageDescription'] = 'Record your own sounds and vocals as samples in Jamsheet songs.'
        info['NSPhotoLibraryAddUsageDescription'] = 'Save exported Jamsheet timeline videos to your photo library.'
    if tv:
        info['TVTopShelfImage'] = {
            'TVTopShelfPrimaryImage': 'Top Shelf Image',
            'TVTopShelfPrimaryImageWide': 'Top Shelf Image Wide',
        }
    else:
        info['UIFileSharingEnabled'] = True
        info['LSSupportsOpeningDocumentsInPlace'] = True
    (target / 'Info.plist').write_bytes(plistlib.dumps(info))
    (target / 'PkgInfo').write_bytes(b'APPL????')


if __name__ == '__main__':
    main()
