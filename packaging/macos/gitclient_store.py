"""Sign Git Client for the Mac App Store using the existing native Orion bundler."""
import argparse
import os
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import tempfile

import bundle

IDENTIFIER = 'com.orion.gitclient'
NAME = 'Orion Git Client'
SANDBOX = 'com.apple.security.app-sandbox'


def entitlements(profile):
    team, = profile['TeamIdentifier']
    app_id = team + '.' + IDENTIFIER
    grants = profile['Entitlements']
    if (grants.get('com.apple.application-identifier') != app_id or
            grants.get('com.apple.developer.team-identifier') != team or
            grants.get('com.apple.security.get-task-allow') or profile.get('ProvisionedDevices') or
            profile.get('ProvisionsAllDevices') or 'OSX' not in profile['Platform']):
        raise ValueError('Expected a Mac App Store distribution profile for ' + IDENTIFIER)
    return {
        'com.apple.application-identifier': app_id, 'com.apple.developer.team-identifier': team,
        SANDBOX: True, 'com.apple.security.network.client': True,
        'com.apple.security.files.user-selected.read-write': True,
        'com.apple.security.files.bookmarks.app-scope': True,
    }


def install_git(source, lua, contents):
    helpers = contents / 'Helpers'
    helpers.mkdir()
    resources = contents / 'Resources'
    templates = resources / 'git-templates'
    (templates / 'info').mkdir(parents=True)
    for template in ('description', 'info/exclude'):
        shutil.copyfile(source / 'templates' / template, templates / template)
    for tool in ('git', 'git-remote-http', 'contrib/credential/osxkeychain/git-credential-osxkeychain'):
        path = source / tool
        if any(not dep.startswith(bundle.SYSTEM_PREFIXES) for dep in bundle.dependencies(path)):
            raise ValueError(f'External library in Git helper {path}')
        shutil.copy2(path, helpers / path.name)
    (helpers / 'git-remote-https').symlink_to('git-remote-http')
    for command in ('upload-pack', 'receive-pack', 'upload-archive'):
        (helpers / ('git-' + command)).symlink_to('git')
    licenses = resources / 'share/orion/licenses'
    shutil.copyfile('LICENSE', licenses / 'Orion.txt')
    shutil.copyfile(source / 'COPYING', licenses / 'Git.txt')
    shutil.copyfile(source.parent / (source.name + '.tar.xz'), licenses / (source.name + '.tar.xz'))
    shutil.copyfile(Path(__file__).with_name('gitclient-store.mk'), licenses / 'gitclient-store.mk')
    lua_header = (lua / 'src/lua.h').read_text()
    (licenses / 'Lua.txt').write_text(lua_header[lua_header.rindex('Copyright (C)'):].split('*/')[0])


def sign(contents, signing_id, grants):
    app = contents.parent
    with tempfile.TemporaryDirectory() as work:
        def sign_one(path, settings=None):
            cmd = ['codesign', '--force', '--sign', signing_id, '--timestamp=none']
            if settings:
                plist = Path(work) / 'entitlements.plist'
                plist.write_bytes(plistlib.dumps(settings))
                cmd.extend(['--entitlements', str(plist)])
            subprocess.run([*cmd, path], check=True)

        for path in sorted((contents / 'Frameworks').iterdir()):
            sign_one(path)
        for path in sorted((contents / 'Helpers').iterdir()):
            if not path.is_symlink():
                sign_one(path, {SANDBOX: True, 'com.apple.security.inherit': True})
        sign_one(app, grants)
    subprocess.run(['codesign', '--verify', '--deep', '--strict', app], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('objects', 'git', 'lua', 'profile', 'output'):
        parser.add_argument('--' + key, required=True, type=Path)
    for key in ('application-identity', 'installer-identity', 'version', 'build'):
        parser.add_argument('--' + key, required=True)
    args = parser.parse_args()
    if not (args.application_identity and args.installer_identity and re.fullmatch('[1-9][0-9]*', args.build)
            and re.fullmatch(r'[0-9]+(?:\.[0-9]+){1,2}', args.version)):
        parser.error('Supply distribution identities, marketing version and positive build number')
    grants = entitlements(plistlib.loads(subprocess.check_output(['security', 'cms', '-D', '-i', args.profile])))
    folder = args.output.resolve() / f'{args.version}-{args.build}'
    folder.mkdir(parents=True, exist_ok=True)
    pkg = folder / f'gitclient-{args.version}-{args.build}.pkg'
    if pkg.exists():
        raise FileExistsError(pkg)
    app = bundle.make_bundle(argparse.Namespace(
        app='gitclient', source='gitclient', version=args.version, bundle_id=IDENTIFIER,
        bundle=folder / (NAME + '.app'), binary=args.objects / 'bin/gitclient',
        share=args.objects / 'share', runtime_libs=args.objects / 'lib',
        icon=Path('apps/gitclient/share/icon.png'), plugins=None, ledger_sandbox_smoke=False))
    contents = app / 'Contents'
    resources = contents / 'Resources'
    info = plistlib.loads((contents / 'Info.plist').read_bytes())
    info.update(CFBundleName=NAME, CFBundleDisplayName=NAME, CFBundleVersion=args.build,
                CFBundleSupportedPlatforms=['MacOSX'], LSMinimumSystemVersion=os.environ['MACOSX_DEPLOYMENT_TARGET'],
                NSHumanReadableCopyright='© 2026 Igor Chernakov', ITSAppUsesNonExemptEncryption=False)
    (contents / 'Info.plist').write_bytes(plistlib.dumps(info))
    shutil.copyfile(args.profile, contents / 'embedded.provisionprofile')
    shutil.copyfile(Path(__file__).with_name('GitClientPrivacy.xcprivacy'), resources / 'PrivacyInfo.xcprivacy')
    # The demo repository generator is a website/test fixture, not runtime code.
    shutil.rmtree(resources / 'share/gitclient/demo')
    install_git(args.git, args.lua, contents)
    attrs = subprocess.check_output(['xattr', '-r', app], text=True)
    if 'com.apple.quarantine' in attrs:
        raise ValueError('The staged app still contains quarantined resources')
    sign(contents, args.application_identity, grants)
    subprocess.run(['productbuild', '--component', app, '/Applications', '--sign', args.installer_identity, pkg], check=True)
    subprocess.run(['pkgutil', '--check-signature', pkg], check=True)
    print(pkg)


if __name__ == '__main__':
    main()
