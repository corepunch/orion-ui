#!/usr/bin/env python3
"""Stage a native Ledger build with public Appwrite connection settings."""
import argparse
import json
from pathlib import Path
import re
import shutil
from tempfile import TemporaryDirectory

from tools.release_profiles import ReleaseProfileError, cloud_route, filter_stage


def appwrite_id(value):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]{0,35}", value):
        raise argparse.ArgumentTypeError("expected an Appwrite ID (1–36 ASCII characters)")
    return value


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="Build root with bin/ledger, lib and share")
    parser.add_argument("destination", type=Path, help="New directory for the configured client")
    parser.add_argument("--project-id", required=True, type=appwrite_id)
    parser.add_argument("--function-id", required=True, type=appwrite_id)
    parser.add_argument("--login", action="store_true", help="Enable email/password sign-in")
    parser.add_argument("--signup", action="store_true", help="Enable email/password registration")
    parser.add_argument("--demo-function-id", type=appwrite_id,
                        help="Enable the approved German Musterfirma demo through this Function")
    parser.add_argument("--deletion-policy", choices=("synthetic-r1",),
                        help="Enable account deletion under the installed synthetic qualification policy")
    args = parser.parse_args()
    if not (args.login or args.signup or demo):
        parser.error("select at least one of --login, --signup, or --demo-function-id")
    if args.demo_function_id == args.function_id:
        parser.error("use distinct private and public demo Function IDs")

    build, destination = args.build.resolve(), args.destination.resolve()
    if build == destination or build in destination.parents:
        parser.error("stage the client outside the source build directory")
    if not (build / "bin/ledger").is_file() or not all((build / entry).is_dir() for entry in
            ("lib", "share/ledger", "share/orion")):
        parser.error("build the native Ledger application and its runtime resources first")

    config = cloud_route(args.project_id, args.function_id, login=args.login, signup=args.signup,
                         demo_function_id=args.demo_function_id, deletion_policy=args.deletion_policy)
    try:
        destination.mkdir()
    except OSError as error:
        parser.exit(1, f"{error}\n")
    try:
        with TemporaryDirectory(prefix="orion-cloud-client.", dir=destination) as temporary:
            stage = Path(temporary)
            (stage / "bin").mkdir()
            shutil.copy2(build / "bin/ledger", stage / "bin")
            shutil.copytree(build / "lib", stage / "lib")
            for app in ("ledger", "orion"):
                shutil.copytree(build / "share" / app, stage / "share" / app)
            filter_stage(stage, "cloud-client", build / "share/ledger/configurations")
            (stage / "share/ledger/appwrite-v5.json").write_text(
                json.dumps(config, separators=(",", ":")) + "\n", encoding="utf-8"
            )
            for entry in ("bin", "lib", "share"):
                (stage / entry).rename(destination / entry)
    except (OSError, ReleaseProfileError, ValueError) as error:
        shutil.rmtree(destination)
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
