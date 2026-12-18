#!/usr/bin/env python3
"""Install and launch an app on one explicitly selected available Apple simulator."""
import argparse
import json
from pathlib import Path
import plistlib
import subprocess


def simctl(*args):
    subprocess.run(['xcrun', 'simctl', *args], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('app', type=Path)
    parser.add_argument('--family', choices=('ipad', 'iphone', 'tv'), default='ipad')
    parser.add_argument('--device', help='simulator name or UDID; defaults to a booted device of the family, then the first available one')
    args = parser.parse_args()
    devices = json.loads(subprocess.check_output(['xcrun', 'simctl', 'list', 'devices', 'available', '--json']))
    prefix = {'iphone': 'iPhone', 'ipad': 'iPad', 'tv': 'Apple TV'}[args.family]
    runtime = 'tvOS' if args.family == 'tv' else 'iOS'
    matches = [device for group in devices['devices'].values() for device in group
               if device.get('isAvailable') and device['name'].startswith(prefix)]
    if args.device:
        matches = [device for device in matches if args.device in (device['name'], device['udid'])]
        if len(matches) > 1:
            raise SystemExit('More than one simulator has that name; use DEVICE=<UDID>')
    if not matches:
        raise SystemExit(f'No matching available {prefix} simulator. Use an available {runtime} simulator or set DEVICE=<{prefix} UDID>.')
    device = sorted(matches, key=lambda device: device['state'] != 'Booted')[0]
    udid = device['udid']
    print('Launching on ' + device['name'] + ' (' + udid + ')', flush=True)
    if device['state'] != 'Booted':
        if any(d['state'] == 'Booted' for group in devices['devices'].values() for d in group):
            raise SystemExit('A different simulator is running. Leave it active or shut it down before switching.')
        simctl('boot', udid)
    sdk = 'appletvsimulator' if args.family == 'tv' else 'iphonesimulator'
    platform = subprocess.check_output(['xcrun', '--sdk', sdk, '--show-sdk-platform-path'], text=True).strip()
    simulator = Path(platform).parents[1] / 'Applications/Simulator.app'
    if simulator.is_dir():
        subprocess.run(['open', '-a', str(simulator), '--args', '-CurrentDeviceUDID', udid], check=True)
    else:
        print('Simulator.app is unavailable; launching through the simulator service.', flush=True)
    simctl('bootstatus', udid, '-b')
    simctl('install', udid, str(args.app.resolve()))
    bundle_id = plistlib.loads((args.app / 'Info.plist').read_bytes())['CFBundleIdentifier']
    simctl('launch', '--terminate-running-process', udid, bundle_id)


if __name__ == '__main__':
    main()
