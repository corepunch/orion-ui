#!/usr/bin/env python3
"""Package the native PencilTest executable for the Mac App Store."""
import argparse
from datetime import datetime, timezone
import gzip
import hashlib
import os
from pathlib import Path
import plistlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from xml.etree import ElementTree

import bundle
from penciltest_examples import EXAMPLES

IDENTIFIER = 'com.orion.penciltest'
NAME = 'PencilTest'
SANDBOX = 'com.apple.security.app-sandbox'
MINIMUM_SYSTEM_VERSION = '13.0'
CATEGORY = 'public.app-category.graphics-design'
RUNTIME_LIBS = frozenset({
    'libplatform.dylib', 'libkernel.dylib', 'libuser.dylib',
    'libcommctl.dylib', 'libscript.dylib', 'imageeditor_components.dylib',
})
ROOT = Path(__file__).resolve().parents[2]


def entitlements(profile, now=None):
    """Reject non-distribution profiles and grant only local document access."""
    teams = profile.get('TeamIdentifier', [])
    if len(teams) != 1 or not teams[0]:
        raise ValueError('Expected exactly one team in the distribution profile')
    team = teams[0]
    app_id = team + '.' + IDENTIFIER
    grants = profile.get('Entitlements', {})
    expiry = profile.get('ExpirationDate')
    now = now or datetime.now(timezone.utc)
    if expiry and expiry.tzinfo is None:
        expiry = expiry.replace(tzinfo=timezone.utc)
    if (grants.get('com.apple.application-identifier') != app_id or
            grants.get('com.apple.developer.team-identifier') != team or
            grants.get('com.apple.security.get-task-allow') or grants.get('get-task-allow') or
            profile.get('ProvisionedDevices') or profile.get('ProvisionsAllDevices') or
            'OSX' not in profile.get('Platform', []) or not expiry or expiry <= now):
        raise ValueError('Expected a valid Mac App Store distribution profile for ' + IDENTIFIER)
    return {
        'com.apple.application-identifier': app_id,
        'com.apple.developer.team-identifier': team,
        SANDBOX: True,
        'com.apple.security.files.user-selected.read-write': True,
    }


def signing_identity(profile, requested, identities):
    """Resolve an installed signing identity that the profile actually grants."""
    certificates = {hashlib.sha1(cert).hexdigest().upper()
                    for cert in profile.get('DeveloperCertificates', [])}
    matches = []
    for line in identities.splitlines():
        match = re.search(r'\b([A-F0-9]{40})\s+"([^\"]+)"', line)
        if (match and 'CSSMERR_' not in line and match[1] in certificates and
                (requested.upper() == match[1] or requested == match[2])):
            matches.append(match[1])
    if len(matches) != 1:
        raise ValueError('Choose an installed Apple Distribution identity granted by this profile')
    return matches[0]


def digest(path):
    checksum = hashlib.sha256()
    with path.open('rb') as src:
        for chunk in iter(lambda: src.read(1024 * 1024), b''):
            checksum.update(chunk)
    return checksum.hexdigest()


def verify_examples(source, staged):
    """The release ships the complete authorized six-example pack, not a stale subset."""
    source, staged = source.resolve(), staged.resolve()
    if source == staged or source in staged.parents or staged in source.parents:
        raise ValueError('The source and staged example directories must be separate')
    index = staged / 'index.txt'
    if (not index.is_file() or index.is_symlink() or
            index.read_text(encoding='utf-8').splitlines() != list(EXAMPLES)):
        raise ValueError('Missing or incorrect staged PencilTest example index')
    suffixes = ('.ptf', '.ptf.gz')
    files = {path.name for path in staged.iterdir() if path.name.lower().endswith(suffixes)}
    if files != set(EXAMPLES):
        raise ValueError('The staged PencilTest pack must contain exactly the six selected projects')
    for name in EXAMPLES:
        master, copy = source / name, staged / name
        if (not master.is_file() or not copy.is_file() or master.is_symlink() or copy.is_symlink() or
                master.stat().st_size == 0 or digest(master) != digest(copy)):
            raise ValueError(f'PencilTest example does not match the authorized source: {name}')


def localizations(resources):
    """Expose the actual XML catalog languages to macOS and the App Store."""
    folder = resources / 'share/imageeditor/penciltest/locale'
    languages = {'en'}
    for path in sorted(folder.glob('*.xml')):
        if ElementTree.parse(path).getroot().get('language') != path.stem:
            raise ValueError(f'PencilTest localization filename/language mismatch: {path.name}')
        languages.add(path.stem)
    for language in sorted(languages):
        translated = resources / (language + '.lproj')
        translated.mkdir()
        (translated / 'InfoPlist.strings').write_text(
            f'"CFBundleDisplayName" = "{NAME}";\n"CFBundleName" = "{NAME}";\n', encoding='utf-8')
    return ['en'] + sorted(languages - {'en'})


def select_runtime_libs(source, destination):
    """Limit the shared bundler to the dylibs actually required by PencilTest."""
    destination.mkdir()
    for name in sorted(RUNTIME_LIBS):
        path = source / name
        if not bundle.is_macho(path):
            raise ValueError(f'Missing PencilTest runtime library: {path}')
        shutil.copyfile(path, destination / name)
        shutil.copymode(path, destination / name)


def verify_runtime(contents, expected_arches):
    """Reject host libraries, absent architectures and unrelated app plugins."""
    frameworks = contents / 'Frameworks'
    if {path.name for path in frameworks.iterdir()} != RUNTIME_LIBS or (contents / 'PlugIns').exists():
        raise ValueError('Unexpected library or plugin in PencilTest bundle')
    for binary in [contents / 'MacOS/penciltest', *sorted(frameworks.iterdir())]:
        architectures = set(bundle.run(['lipo', '-archs', str(binary)], capture=True).stdout.split())
        if architectures != expected_arches:
            raise ValueError(f'Unexpected architecture in {binary.name}: {architectures}')
        for dependency in bundle.dependencies(binary):
            if dependency.startswith(bundle.SYSTEM_PREFIXES):
                continue
            if not (dependency.startswith('@rpath/') and dependency[len('@rpath/'):] in RUNTIME_LIBS):
                raise ValueError(f'Unexpected dependency in {binary.name}: {dependency}')
        for rpath in bundle.load_commands(binary):
            if rpath not in ('@loader_path', '@loader_path/../lib', '@executable_path/../lib'):
                raise ValueError(f'Unexpected runtime search path in {binary.name}: {rpath}')


def verify_xattrs(app):
    # macOS attaches com.apple.provenance to newly created files and does not
    # remove it even when xattr -c succeeds. It is OS bookkeeping, not a
    # source resource. Reject every other attribute (especially quarantine).
    attributes = bundle.run(['xattr', '-r', str(app)], capture=True).stdout.splitlines()
    if any(line.rsplit(': ', 1)[-1] != 'com.apple.provenance' for line in attributes):
        raise ValueError('The staged PencilTest app still contains extended attributes')
    for path in app.rglob('*'):
        if path.is_symlink():
            attributes = bundle.run(['xattr', '-s', str(path)], capture=True).stdout.splitlines()
            if any(name != 'com.apple.provenance' for name in attributes):
                raise ValueError(f'The staged PencilTest app contains symlink extended attributes: {path}')


def clear_xattrs(app):
    bundle.run(['xattr', '-cr', str(app)], capture=True)
    for path in app.rglob('*'):
        if path.is_symlink():
            bundle.run(['xattr', '-cs', str(path)], capture=True)
    verify_xattrs(app)


def verify_sidecar(data):
    """Check AppleDouble metadata in the Installer payload, not the extracted FS."""
    if len(data) < 26 or struct.unpack_from('>II', data) != (0x00051607, 0x00020000):
        raise ValueError('Malformed AppleDouble payload entry')
    count = struct.unpack_from('>H', data, 24)[0]
    for i in range(count):
        kind, offset, length = struct.unpack_from('>III', data, 26 + 12 * i)
        if offset + length > len(data):
            raise ValueError('Malformed AppleDouble payload metadata')
        if kind == 2 and length == 0:  # no resource fork
            continue
        if kind != 9 or length < 32 or any(data[offset:offset + 32]):
            raise ValueError('Unexpected Finder/resource metadata in Installer payload')
        if length == 32:
            continue
        attr = (offset + 35) & ~3
        if data[attr:attr + 4] != b'ATTR' or attr + 36 > len(data):
            raise ValueError('Unexpected AppleDouble extended attribute format')
        total, data_start, data_length = struct.unpack_from('>III', data, attr + 8)
        if total > len(data) or data_start + data_length > total:
            raise ValueError('Malformed AppleDouble extended attributes')
        attrs = struct.unpack_from('>H', data, attr + 34)[0]
        at = attr + 36
        for _ in range(attrs):
            if at + 11 > data_start:
                raise ValueError('Malformed AppleDouble extended attribute entry')
            value_offset, value_length, flags, name_length = struct.unpack_from('>IIHB', data, at)
            end = at + 11 + name_length
            if end > data_start or value_offset < data_start or value_offset + value_length > total:
                raise ValueError('Malformed AppleDouble extended attribute entry')
            name = data[at + 11:end]
            if name != b'com.apple.provenance\0':
                raise ValueError(f'Unexpected extended attribute in Installer payload: {name!r}')
            at = (end + 3) & ~3


def verify_payload(pkg):
    # productbuild may preserve the unavoidable provenance in AppleDouble
    # sidecars. Inspect the actual compressed cpio stream, because extracting
    # files would add new provenance records and obscure the package evidence.
    with tempfile.TemporaryDirectory(prefix='penciltest-payload-') as work:
        expansion = Path(work) / 'expanded'
        bundle.run(['pkgutil', '--expand', str(pkg), str(expansion)], capture=True)
        payloads = list(expansion.rglob('Payload'))
        if len(payloads) != 1:
            raise ValueError('Expected exactly one PencilTest installer component')
        with gzip.open(payloads[0], 'rb') as stream:
            while True:
                header = stream.read(76)
                if len(header) != 76 or header[:6] != b'070707':
                    raise ValueError('Unexpected legacy Installer cpio payload')
                name_size = int(header[59:65], 8)
                size = int(header[65:76], 8)
                if not 1 <= name_size <= 4096:
                    raise ValueError('Malformed Installer cpio filename size')
                name = stream.read(name_size)
                if not name or name[-1:] != b'\0':
                    raise ValueError('Malformed Installer cpio filename')
                name = name[:-1].decode('utf-8')
                if name == 'TRAILER!!!':
                    break
                if Path(name).name.startswith('._'):
                    if size > 1024 * 1024:
                        raise ValueError('Unexpected oversized AppleDouble payload entry')
                    verify_sidecar(stream.read(size))
                else:
                    # No whole-file allocation, even for large example projects.
                    remaining = size
                    while remaining:
                        chunk = stream.read(min(remaining, 1024 * 1024))
                        if not chunk:
                            raise ValueError('Truncated Installer cpio payload')
                        remaining -= len(chunk)


def sign(contents, identity, grants):
    app = contents.parent
    with tempfile.TemporaryDirectory(prefix='penciltest-signing-') as work:
        entitlements_file = Path(work) / 'entitlements.plist'
        entitlements_file.write_bytes(plistlib.dumps(grants))
        command = ['codesign', '--force', '--sign', identity, '--timestamp=none']
        for library in sorted((contents / 'Frameworks').iterdir()):
            bundle.run([*command, str(library)], capture=True)
            bundle.run(['codesign', '--verify', '--strict', str(library)], capture=True)
        bundle.run([*command, '--entitlements', str(entitlements_file),
                    '--generate-entitlement-der', str(app)], capture=True)
    bundle.run(['codesign', '--verify', '--deep', '--strict', str(app)], capture=True)
    verified = subprocess.check_output(['codesign', '-d', '--entitlements', ':-', str(app)], stderr=subprocess.DEVNULL)
    if plistlib.loads(verified) != grants:
        raise ValueError('The signed PencilTest entitlements differ from the requested grants')
    verify_xattrs(app)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('objects', 'profile', 'output', 'examples'):
        parser.add_argument('--' + key, required=True, type=Path)
    for key in ('application-identity', 'installer-identity', 'version', 'build'):
        parser.add_argument('--' + key, required=True)
    parser.add_argument('--arch', default='arm64', choices=['arm64', 'x86_64', 'universal'])
    args = parser.parse_args()
    if not (args.application_identity and args.installer_identity and re.fullmatch('[1-9][0-9]*', args.build)
            and re.fullmatch(r'[0-9]+(?:\.[0-9]+){1,2}', args.version)):
        parser.error('Supply distribution identities, marketing version and positive build number')
    minimum = os.environ.get('MACOSX_DEPLOYMENT_TARGET', MINIMUM_SYSTEM_VERSION)
    if not re.fullmatch(r'[0-9]+(?:\.[0-9]+){1,2}', minimum):
        parser.error('Invalid MACOSX_DEPLOYMENT_TARGET')
    profile = plistlib.loads(subprocess.check_output(['security', 'cms', '-D', '-i', args.profile]))
    grants = entitlements(profile)
    identities = subprocess.check_output(['security', 'find-identity', '-v', '-p', 'codesigning'], text=True)
    identity = signing_identity(profile, args.application_identity, identities)
    verify_examples(args.examples, args.objects / 'share/imageeditor/penciltest/examples')
    folder = args.output.resolve() / f'{args.version}-{args.build}'
    folder.mkdir(parents=True, exist_ok=True)
    pkg = folder / f'PencilTest-{args.version}-{args.build}.pkg'
    if pkg.exists():
        raise FileExistsError(pkg)
    with tempfile.TemporaryDirectory(prefix='penciltest-runtime-') as work:
        runtime = Path(work) / 'lib'
        select_runtime_libs(args.objects / 'lib', runtime)
        app = bundle.make_bundle(argparse.Namespace(
            app='penciltest', source='imageeditor', version=args.version, bundle_id=IDENTIFIER,
            bundle=folder / (NAME + '.app'), binary=args.objects / 'bin/penciltest',
            share=args.objects / 'share', runtime_libs=runtime,
            icon=ROOT / 'packaging/ipad/icons/penciltest.png', plugins=None, ledger_sandbox_smoke=False))
    contents = app / 'Contents'
    resources = contents / 'Resources'
    info = plistlib.loads((contents / 'Info.plist').read_bytes())
    info.update(CFBundleName=NAME, CFBundleDisplayName=NAME, CFBundleVersion=args.build,
                CFBundleSupportedPlatforms=['MacOSX'], LSMinimumSystemVersion=minimum,
                LSApplicationCategoryType=CATEGORY, CFBundleLocalizations=localizations(resources),
                NSHumanReadableCopyright='© 2026 Igor Chernakov', ITSAppUsesNonExemptEncryption=False)
    (contents / 'Info.plist').write_bytes(plistlib.dumps(info))
    shutil.copyfile(args.profile, contents / 'embedded.provisionprofile')
    # Reuse the same manifest maintained for the shared PencilTest implementation.
    shutil.copyfile(ROOT / 'packaging/ipad/PencilTestPrivacy.xcprivacy', resources / 'PrivacyInfo.xcprivacy')
    verify_examples(args.examples, resources / 'share/imageeditor/penciltest/examples')
    expected_arches = {'arm64', 'x86_64'} if args.arch == 'universal' else {args.arch}
    verify_runtime(contents, expected_arches)
    clear_xattrs(app)
    sign(contents, identity, grants)
    subprocess.run(['productbuild', '--component-compression', 'legacy', '--component', app,
                    '/Applications', '--sign', args.installer_identity, pkg], check=True)
    subprocess.run(['pkgutil', '--check-signature', pkg], check=True)
    verify_payload(pkg)
    print(pkg)


if __name__ == '__main__':
    main()
