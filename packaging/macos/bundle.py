#!/usr/bin/env python3
"""Package a native Orion executable as a self-contained macOS app bundle."""
import argparse
import os
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from comics_book import NAME as COMICS_BOOK_NAME, verify_book


SYSTEM_PREFIXES = ('/System/Library/', '/usr/lib/', '/Library/Apple/System/Library/')
LEDGER_SMOKE_NAME = 'Ledger Sandbox Smoke.app'
LEDGER_SMOKE_ID = 'com.orion.ledger.sandbox-smoke'
LEDGER_SMOKE_ENTITLEMENTS = Path(__file__).with_name('ledger-sandbox-smoke.plist')
ICON_SIZES = (
    ('icon_16x16.png', 16), ('icon_16x16@2x.png', 32),
    ('icon_32x32.png', 32), ('icon_32x32@2x.png', 64),
    ('icon_128x128.png', 128), ('icon_128x128@2x.png', 256),
    ('icon_256x256.png', 256), ('icon_256x256@2x.png', 512),
    ('icon_512x512.png', 512), ('icon_512x512@2x.png', 1024),
)
DISPLAY_NAMES = {
    'browser': 'Browser', 'filemanager': 'File Manager', 'formeditor': 'Form Editor',
    'gitclient': 'Git Client', 'groove': 'Jamsheet', 'helloworld': 'Hello World',
    'imageeditor': 'Image Editor', 'ledger': 'Ledger', 'penciltest': 'Pencil Test',
    'socialfeed': 'Social Feed', 'taskmanager': 'Task Manager', 'terminal': 'Terminal',
    'vibeoffice': 'Vibe Office',
}


def display_name(app):
    return DISPLAY_NAMES.get(app, app.replace('-', ' ').title())


def run(args, *, capture=False):
    return subprocess.run(args, check=True, text=capture, capture_output=capture)


def is_macho(path):
    if not path.is_file():
        return False
    result = subprocess.run(['file', '-b', str(path)], check=True, text=True, capture_output=True)
    return 'Mach-O' in result.stdout


def load_commands(path):
    result = run(['otool', '-l', str(path)], capture=True).stdout
    rpaths = []
    lines = result.splitlines()
    for i, line in enumerate(lines):
        if line.strip() == 'cmd LC_RPATH' and i + 2 < len(lines):
            match = re.search(r'path (.+?) \(offset \d+\)', lines[i + 2].strip())
            if match:
                rpaths.append(match.group(1))
    return rpaths


def dependencies(path):
    result = run(['otool', '-L', str(path)], capture=True).stdout
    deps = []
    for line in result.splitlines()[1:]:
        match = re.match(r'\s+(.+?) \(compatibility version ', line)
        if match:
            deps.append(match.group(1))
    return deps


def expand_path(value, loader, origin, executable):
    if value.startswith('@loader_path/'):
        suffix = value[len('@loader_path/'):]
        return [loader.parent / suffix, origin.parent / suffix]
    if value.startswith('@executable_path/'):
        suffix = value[len('@executable_path/'):]
        return [executable.parent / suffix]
    if value.startswith('/'):
        return [Path(value)]
    return []


def resolve_dependency(value, loader, origin, executable, frameworks, runtime_libs):
    candidates = expand_path(value, loader, origin, executable)
    if value.startswith('@rpath/'):
        suffix = value[len('@rpath/'):]
        for rpath in load_commands(loader):
            for base in expand_path(rpath, loader, origin, executable):
                candidates.append(base / suffix)
        candidates.extend((frameworks / suffix, runtime_libs / suffix))
    for candidate in candidates:
        if candidate.is_file():
            return candidate.resolve()
    return None


def set_rpath(path, wanted):
    if wanted not in load_commands(path):
        run(['install_name_tool', '-add_rpath', wanted, str(path)], capture=True)


def external_dependencies(executable, frameworks, runtime_libs, plugins):
    origins = {executable: executable}
    queue = [executable]
    queue.extend(path for path in frameworks.iterdir() if is_macho(path))
    for path in queue[1:]:
        origins[path] = runtime_libs / path.name
    if plugins:
        directory = executable.parent.parent / 'PlugIns'
        directory.mkdir(parents=True, exist_ok=True)
        libraries = sorted(plugins.glob('*.dylib'))
        if not libraries:
            raise SystemExit(f'Missing Scener plugins in {plugins}')
        for origin in libraries:
            path = directory / origin.name
            shutil.copy2(origin, path)
            run(['install_name_tool', '-id', f'@rpath/{path.name}', str(path)], capture=True)
            origins[path] = origin
            queue.append(path)

    processed = set()
    while queue:
        loader = queue.pop(0)
        if loader in processed:
            continue
        processed.add(loader)
        origin = origins.get(loader, loader)
        if loader == executable or loader.parent.name == 'PlugIns':
            set_rpath(loader, '@executable_path/../lib')
        else:
            set_rpath(loader, '@loader_path')
        for dep in dependencies(loader):
            if loader != executable and dep == f'@rpath/{loader.name}':
                continue
            if dep.startswith(SYSTEM_PREFIXES):
                continue
            dep_path = Path(dep)
            if dep_path.is_absolute():
                resolved = dep_path.resolve() if dep_path.is_file() else None
            elif dep.startswith('@rpath/'):
                suffix = dep[len('@rpath/'):]
                bundled = frameworks / suffix
                if bundled.is_file():
                    continue
                resolved = resolve_dependency(dep, loader, origin, executable, frameworks, runtime_libs)
            else:
                resolved = resolve_dependency(dep, loader, origin, executable, frameworks, runtime_libs)
            if resolved is None:
                raise SystemExit(f'Cannot bundle non-system dependency {dep!r} used by {loader}')
            if '.framework/' in str(resolved):
                raise SystemExit(f'Cannot bundle non-system framework dependency {dep!r}; bundle it manually')

            dest = frameworks / resolved.name
            if dest.exists():
                if not is_macho(dest):
                    raise SystemExit(f'Bundle dependency path is not a Mach-O library: {dest}')
            else:
                shutil.copy2(resolved, dest)
                origins[dest] = resolved
                run(['install_name_tool', '-id', f'@rpath/{dest.name}', str(dest)], capture=True)
                set_rpath(dest, '@loader_path')
                queue.append(dest)
            run(['install_name_tool', '-change', dep, f'@rpath/{dest.name}', str(loader)], capture=True)


def square_icon(icon, workdir):
    # A non-square fallback (the Orion logo) is centred on a square canvas before scaling.
    info = run(['sips', '-g', 'pixelWidth', '-g', 'pixelHeight', str(icon)], capture=True).stdout
    width, height = (int(v) for v in re.findall(r'pixel(?:Width|Height): (\d+)', info))
    if width == height:
        return icon
    side = max(width, height)
    square = workdir / 'icon-square.png'
    run(['sips', '-p', str(side), str(side), '--padColor', '0D0A1C', str(icon), '--out', str(square)], capture=True)
    return square


def make_icon(icon, resources, app):
    iconset = resources / f'{app}.iconset'
    iconset.mkdir()
    try:
        icon = square_icon(icon, iconset)
        for filename, pixels in ICON_SIZES:
            run(['sips', '-z', str(pixels), str(pixels), str(icon),
                 '--out', str(iconset / filename)], capture=True)
        run(['iconutil', '-c', 'icns', '-o', str(resources / f'{app}.icns'), str(iconset)], capture=True)
    finally:
        shutil.rmtree(iconset, ignore_errors=True)


def copy_resource(source, destination):
    # Package the data fork, without Finder or download metadata from the source.
    with open(source, 'rb') as src, open(destination, 'wb') as dst:
        shutil.copyfileobj(src, dst)
    shutil.copymode(source, destination)
    return destination


def copy_app_resources(source, destination, *, ledger_smoke=False):
    if not ledger_smoke and source.name != 'ledger':
        if source.is_dir():
            shutil.copytree(source, destination, copy_function=copy_resource)
        return
    # Apply the same country gate as the downloadable release, before signing.
    # The source tree and the ordinary development share stay intact.
    root = Path(__file__).resolve().parents[2]
    tools = root / 'apps/ledger/tools'
    with tempfile.TemporaryDirectory(prefix='orion-bundle.') as stage:
        staged = Path(stage) / 'root/orion/share/ledger'
        shutil.copytree(source, staged, symlinks=True)
        run([sys.executable, '-I', str(tools / 'release_profiles.py'), 'stage',
             '--stage-root', stage, '--layout', 'bundle', '--source-configurations',
             str(root / 'apps/ledger/share/configurations'), *([] if ledger_smoke else ['--r1'])])
        shutil.move(staged, destination)


def sign_bundle(bundle, frameworks, *, ledger_smoke=False):
    if ledger_smoke:
        # Apply sandbox entitlements only to the application, not to dylibs.
        for library in sorted(frameworks.iterdir()):
            if is_macho(library):
                run(['codesign', '--force', '--sign', '-', '--timestamp=none', str(library)], capture=True)
        run(['codesign', '--force', '--sign', '-', '--timestamp=none',
             '--entitlements', str(LEDGER_SMOKE_ENTITLEMENTS), str(bundle)], capture=True)
    else:
        run(['codesign', '--force', '--deep', '--sign', '-', str(bundle)], capture=True)
    run(['codesign', '--verify', '--deep', '--strict', str(bundle)], capture=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--app', required=True)
    parser.add_argument('--source', required=True)
    parser.add_argument('--bundle', type=Path, required=True)
    parser.add_argument('--binary', type=Path, required=True)
    parser.add_argument('--auxiliary', type=Path, action='append', default=[],
                        help='Additional executable to install beside the main executable')
    parser.add_argument('--runtime-libs', type=Path, required=True)
    parser.add_argument('--share', type=Path, required=True)
    parser.add_argument('--icon', type=Path, required=True)
    parser.add_argument('--plugins', type=Path,
                        help='Folder of plugin libraries')
    parser.add_argument('--bundle-id', required=True)
    parser.add_argument('--version', default='1.0')
    parser.add_argument('--ledger-sandbox-smoke', action='store_true',
                        help='Build the isolated, ad-hoc Ledger QA bundle; not a distribution signature')
    args = parser.parse_args()
    if args.ledger_sandbox_smoke and (args.app != 'ledger' or args.source != 'ledger' or
            args.bundle.name != LEDGER_SMOKE_NAME or args.bundle_id != LEDGER_SMOKE_ID or args.plugins):
        parser.error('Ledger sandbox smoke requires the dedicated Ledger QA name and identifier, without plugins')
    bundle = make_bundle(args)
    sign_bundle(bundle, bundle / 'Contents/Frameworks', ledger_smoke=args.ledger_sandbox_smoke)
    print(f'Packaged {bundle}')


def make_bundle(args):
    """Stage a relocatable app before applying the destination's signing policy."""
    if not args.bundle.name.endswith('.app'):
        raise SystemExit('Bundle destination must end in .app')
    if not args.binary.is_file() or not args.icon.is_file():
        raise SystemExit('Expected both the built executable and app icon PNG')
    for auxiliary in getattr(args, 'auxiliary', ()):
        if not auxiliary.is_file():
            raise SystemExit(f'Missing auxiliary executable: {auxiliary}')
    if not (args.share / 'orion').is_dir():
        raise SystemExit(f'Missing built framework resources: {args.share / "orion"}')
    if args.source == 'comics':
        try:
            verify_book(args.share / 'comics/books' / COMICS_BOOK_NAME)
        except (OSError, ValueError, KeyError) as error:
            raise SystemExit(f'Stage the published Comics book with COMICS_BOOK_DIR: {error}')
    for tool in ('codesign', 'file', 'iconutil', 'install_name_tool', 'otool', 'sips'):
        if not shutil.which(tool):
            raise SystemExit(f'Required macOS packaging tool not found: {tool}')

    bundle = args.bundle.resolve()
    contents = bundle / 'Contents'
    macos = contents / 'MacOS'
    resources = contents / 'Resources'
    frameworks = contents / 'Frameworks'
    if bundle.exists():
        shutil.rmtree(bundle)
    macos.mkdir(parents=True)
    resources.mkdir()
    frameworks.mkdir()

    executable = macos / args.app
    shutil.copy2(args.binary, executable)
    for auxiliary in getattr(args, 'auxiliary', ()):
        shutil.copy2(auxiliary, macos / auxiliary.name)
    share_root = resources / 'share'
    shutil.copytree(args.share / 'orion', share_root / 'orion', copy_function=copy_resource)
    copy_app_resources(args.share / args.source, share_root / args.source, ledger_smoke=args.ledger_sandbox_smoke)
    (contents / 'lib').symlink_to('Frameworks')
    (contents / 'share').symlink_to(Path('Resources') / 'share')

    for library in args.runtime_libs.iterdir():
        if args.app == 'scener' and library.name.endswith('_components.dylib'):
            continue
        if is_macho(library):
            shutil.copy2(library, frameworks / library.name)
    external_dependencies(executable, frameworks, args.runtime_libs, args.plugins)
    for auxiliary in getattr(args, 'auxiliary', ()):
        if any(not dep.startswith(SYSTEM_PREFIXES) for dep in dependencies(auxiliary)):
            external_dependencies(macos / auxiliary.name, frameworks, args.runtime_libs, None)
    make_icon(args.icon, resources, args.app)

    name = display_name(args.app)
    info = {
        'CFBundleDevelopmentRegion': 'en',
        'CFBundleDisplayName': name,
        'CFBundleExecutable': args.app,
        'CFBundleIconFile': f'{args.app}.icns',
        'CFBundleIdentifier': args.bundle_id,
        'CFBundleInfoDictionaryVersion': '6.0',
        'CFBundleName': name,
        'CFBundlePackageType': 'APPL',
        'CFBundleShortVersionString': args.version,
        'CFBundleVersion': '1',
        'LSApplicationCategoryType': 'public.app-category.developer-tools',
        'LSMinimumSystemVersion': '11.0',
        'NSHighResolutionCapable': True,
        'NSPrincipalClass': 'NSApplication',
    }
    if args.ledger_sandbox_smoke:
        info.update(CFBundleDisplayName='Ledger Sandbox Smoke', CFBundleName='Ledger Sandbox Smoke',
                    LSApplicationCategoryType='public.app-category.finance')
    if args.app in ('groove', 'gitclient'):
        locale_dir = share_root / args.source / 'locale'
        info['CFBundleLocalizations'] = ['en'] + sorted(p.stem for p in locale_dir.glob('*.xml') if p.stem != 'en')
    if args.app == 'groove':
        for localization in (share_root / 'groove/locale').glob('*.lproj'):
            shutil.copytree(localization, resources / localization.name)
        info['GrooveShareBaseURL'] = os.environ.get('GROOVE_SHARE_BASE_URL', '')
        info['NSMicrophoneUsageDescription'] = 'Record your own sounds and vocals as samples in Jamsheet songs.'
    (contents / 'Info.plist').write_bytes(plistlib.dumps(info, fmt=plistlib.FMT_XML))
    (contents / 'PkgInfo').write_bytes(b'APPL????')
    return bundle


if __name__ == '__main__':
    main()
