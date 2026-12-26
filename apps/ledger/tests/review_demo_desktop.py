"""Native offscreen first-run and direct demo route; no cloud requests.
Run after building test_ledger_cloud_startup_test; --proof optionally saves PNGs.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time
import xml.etree.ElementTree as ET

from review_1c_desktop import ROOT, ids, port, rc, wait, take_shot


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--proof", type=Path)
    args = parser.parse_args()
    proof = args.proof.resolve() if args.proof else None
    if proof:
        proof.mkdir(parents=True, exist_ok=True)
    controls = ids(ROOT / "build/generated/apps/ledger/ledger.h")
    app = ROOT / "build/bin/test_ledger_cloud_startup_test"
    with tempfile.TemporaryDirectory(prefix="ledger-demo-route-") as directory:
        home = Path(directory)
        env = dict(os.environ, HOME=directory, CFFIXED_USER_HOME=directory,
                   XDG_CONFIG_HOME=directory)
        p = port()
        with (home / "app.log").open("w") as log:
            proc = subprocess.Popen([str(app), "--visual-qa", str(p)], cwd=ROOT,
                                    env=env, stdout=log, stderr=log)
            try:
                def window(title):
                    return wait(proc, "list_windows", p, title)

                def click(key, title):
                    return rc(p, f"click_ctrl {controls[key]} {title}")

                def screenshot(name):
                    if proof:
                        take_shot(p, proof / (name + ".png"))

                window("Welcome to Ledger")
                screenshot("welcome")
                click("ID_STORAGE_PICK_LOGIN", "Welcome to Ledger")
                window("Ledger account")
                screenshot("signin")
                click("ID_STORAGE_AUTH_CANCEL", "Ledger account")
                window("Welcome to Ledger")
                click("ID_STORAGE_PICK_DEMO", "Welcome to Ledger")
                window("Open demo database")
                screenshot("demo-picker")
                selected = rc(p, f'get_text {controls["ID_DEMO_PICK_DATABASE"]} Open demo database')
                assert 'ООО "Ромашка" — RU' in selected, selected
                click("ID_DEMO_PICK_DATABASE", "Open demo database")
                time.sleep(.2)
                screenshot("demo-options")
                rc(p, "key 27")
                click("ID_DEMO_PICK_OPEN", "Open demo database")
                window("Главное")
                time.sleep(.35)
                screenshot("romashka")
                files = list(home.rglob("infobase.xml"))
                assert len(files) == 1, files
                assert "ledger-demos" in files[0].parts
                xml = ET.parse(files[0])
                assert 'Ромашка' in xml.find("organizations/organization").get("name")
                assert len(xml.findall("documents/document")) == 16
                assert len(xml.findall("entries/entry")) == 58
                print("Native welcome → named demo → Ромашка: 16 documents, 58 entries.")
            finally:
                if proc.poll() is None:
                    try:
                        rc(p, "stop")
                        proc.wait(timeout=3)
                    except (OSError, RuntimeError, subprocess.TimeoutExpired):
                        proc.terminate()
                        proc.wait(timeout=5)


if __name__ == "__main__":
    main()
