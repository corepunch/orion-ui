"""Portable checks of the Mac App Store signing scope and localized release."""
from pathlib import Path
import json
import re
import unittest
from xml.etree import ElementTree

import gitclient_store as store

ROOT = Path(__file__).resolve().parents[2]
APP = ROOT / 'apps/gitclient'
STORE_TAGS = {'en': 'en-US', 'de': 'de-DE', 'es': 'es-ES', 'fr': 'fr-FR'}


class GitClientStoreTest(unittest.TestCase):
    def test_scoped_profile(self):
        profile = {'Platform': ['OSX'], 'TeamIdentifier': ['TEAM'], 'Entitlements': {
            'com.apple.application-identifier': 'TEAM.' + store.IDENTIFIER,
            'com.apple.developer.team-identifier': 'TEAM'}}
        result = store.entitlements(profile)
        self.assertTrue(result[store.SANDBOX])
        self.assertTrue(result['com.apple.security.files.bookmarks.app-scope'])
        self.assertNotIn('com.apple.security.get-task-allow', result)
        for override in ({'Platform': ['iOS']}, {'TeamIdentifier': ['OTHER']},
                         {'ProvisionedDevices': ['device']}, {'ProvisionsAllDevices': True}):
            with self.assertRaises(ValueError):
                store.entitlements(dict(profile, **override))

    def test_language_coverage(self):
        tags = {'en'}
        keys = None
        for path in sorted((APP / 'share/locale').glob('*.xml')):
            catalog = ElementTree.parse(path).getroot()
            self.assertEqual(catalog.get('language'), path.stem)
            tags.add(path.stem)
            strings = {item.attrib['source']: item.text for item in catalog.iter('string')}
            if keys is None:
                keys = strings.keys()
            self.assertEqual(strings.keys(), keys, path.name)
            for original, localized in strings.items():
                self.assertTrue(localized, (path, original))
                fmt = r'%(?:[-+ #0]*\d*(?:\.\d+)?[hlzt]*[sdiufgxXc%])'
                self.assertEqual(re.findall(fmt, original), re.findall(fmt, localized), (path, original))
            self.assertTrue((APP / 'help' / f'book.{path.stem}.xml').is_file())
            self.assertTrue((ROOT / 'share/locale' / path.name).is_file())
        locales = {STORE_TAGS.get(tag, tag) for tag in tags}
        for section in ('info', 'version'):
            files = list((APP / 'store' / section).glob('*.strings'))
            self.assertEqual(locales, {p.stem for p in files})
            for path in files:
                fields = {k: json.loads(v) for k, v in re.findall(r'^"(.+?)" = (".*");$', path.read_text(), re.M)}
                if section == 'info':
                    self.assertLessEqual(len(fields['subtitle']), 30)
                    self.assertEqual(fields['name'], store.NAME)
                    self.assertTrue(fields['privacyPolicyUrl'].startswith('https://'))
                else:
                    self.assertLessEqual(len(fields['keywords'].encode()), 100)
                    self.assertTrue(0 < len(fields['description']) <= 4000)
                    self.assertTrue(fields['supportUrl'].startswith('https://'))
