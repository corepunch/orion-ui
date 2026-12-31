"""Contract: every static/format key used by PencilTest tooltip paths is localized.

The app and framework load regular (unscoped) catalogs, so top-level
<string> entries are global even when their extraction metadata has where=.
"""
import pathlib
import re
import unittest
import xml.etree.ElementTree as ET

ROOT = pathlib.Path(__file__).resolve().parents[1]
APP = ROOT / "apps/imageeditor"
LANGUAGES = "de es fr it ja ko pt-BR ru zh-Hans".split()
# Format strings are used in snprintf; a literal (%) in a label is not a format.
FORMAT = re.compile(r"%(?:\d+\$)?(?:[-+ #0]*\d*(?:\.\d+)?)?(?:hh|ll|[hljztL])?[diuoxXfFeEgGaAcspn%]")


def string_keys():
    root = ET.parse(APP / "imageeditor.orion").getroot()
    keys = {el.get("tooltip") for el in root.iter() if el.get("tooltip")}
    # Ribbon's icon-only cells fall back to their text or resolved command name.
    commands = {}
    def collect(node, prefix):
        for el in node:
            if el.tag in ("menu", "submenu", "item") and el.get("name"):
                name = prefix + el.get("name")
                if el.get("label"):
                    commands[name] = el.get("label")
                collect(el, name + ".")
    collect(root.find("menus"), "")
    for el in root.findall(".//ribbon//*"):
        if el.tag not in ("Button", "DropDown", "Slider", "Label"):
            continue
        tip = el.get("tooltip") or el.get("text") or commands.get(el.get("command"))
        if tip:
            keys.add(tip)
    for source in (APP / "windows").glob("*.c"):
        code = source.read_text()
        keys.update(re.findall(r"\.tooltip\s*=\s*\"([^\"]+)\"", code))
    # Non-literal initializers, formatted dynamic tips, and shared chrome.
    keys.update([
        "Filled — click for outline", "Outline — click to fill",
        "New layer", "Duplicate layer", "Delete layer", "Move layer up", "Move layer down",
        "Size (px)", "Opacity (%)", "Tolerance", "Gap %s", "%s: %d",
        "Off", "Small", "Medium", "Large",
        "Color %d: #%02X%02X%02X",
        "Frame %d of %d · Cel %u · %d ms: click for the exposure sheet", "No animation",
        "Collapse / restore", "Hide window", "Close active tab",
        "Split Right (Alt: Split Down)", "Split Down (release Alt: Split Right)",
    ])
    return keys


class PencilTestTooltips(unittest.TestCase):
    def test_welcome_labels(self):
        required = {"My Projects", "New Project", "Start with a blank animation", "Browse…",
                    "Open", "Cancel", "Delete", "Coloring example", "Delete Project",
                    "Your saved PencilTest projects will appear here.",
                    "Project storage is unavailable. Use Browse to open a file.",
                    "Showing recent projects. Browse to see all files.",
                    "Delete \"%s\"? This cannot be undone.", "Could not delete this project.",
                    "Delete failed", "New Image", "Width:", "Height:",
                    "Could not open this file. It may be damaged or use an unsupported format.",
                    "%s frames  ·  %s", "Preview unavailable  ·  %s"}
        for language in LANGUAGES:
            strings = {}
            for directory in (ROOT / "share/locale", APP / "penciltest/share/locale"):
                strings.update({el.get("source"): el.text for el in
                                ET.parse(directory / f"{language}.xml").getroot().findall("string") if el.text})
            with self.subTest(language=language):
                self.assertFalse(required - strings.keys(), f"missing welcome labels: {required - strings.keys()}")
                for key in required:
                    self.assertEqual(FORMAT.findall(key), FORMAT.findall(strings[key]), key)

    def test_exact_locale_keys_and_format_parameters(self):
        keys = string_keys()
        for language in LANGUAGES:
            with self.subTest(language=language):
                strings = {}
                for directory in (ROOT / "share/locale", APP / "penciltest/share/locale"):
                    for el in ET.parse(directory / f"{language}.xml").getroot().findall("string"):
                        if el.text:
                            strings[el.get("source")] = el.text
                missing = keys - strings.keys()
                self.assertFalse(missing, f"missing tooltip keys: {sorted(missing)}")
                for key in keys:
                    self.assertEqual(FORMAT.findall(key), FORMAT.findall(strings[key]), key)


if __name__ == "__main__":
    unittest.main()
