"""Build minimal current-schema native snapshots of exact service postings."""
from copy import deepcopy
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

TESTS = Path(__file__).resolve().parent
APP = TESTS.parent
sys.path.insert(0, str(TESTS))
sys.path.insert(0, str(APP / 'appwrite/normalized'))
from year_boundary_test import probe
import schema

PROFILES = ('de-2026', 'gb-2026', 'ie-2026', 'mt-2026')
EXPECTED = {
    'de-2026': (2006, 381, 2387),
    'gb-2026': (2006, 401, 2407),
    'ie-2026': (2006, 461, 2467),
    'mt-2026': (2006, 361, 2367),
}
DOC_TYPES = {
    'de-2026': {'sale': 2, 'purchase': 16},
    'gb-2026': {'sale': 2, 'purchase': 1},
    'ie-2026': {'sale': 2, 'purchase': 1},
    'mt-2026': {'sale': 2, 'purchase': 1},
}
POSTING_PAIRS = {
    'de-2026': {'sale': {(9, 32), (9, 17)}, 'purchase': {(30, 12), (11, 12)}},
    'gb-2026': {'sale': {(2, 7), (2, 5)}, 'purchase': {(8, 4), (3, 4)}},
    'ie-2026': {'sale': {(2, 7), (2, 5)}, 'purchase': {(8, 4), (3, 4)}},
    'mt-2026': {'sale': {(2, 7), (2, 5)}, 'purchase': {(8, 4), (3, 4)}},
}
FIRST_SALE_NUMBER = {'de-2026': 'AR-0001', 'gb-2026': 'SAL-0001',
                     'ie-2026': 'SAL-0001', 'mt-2026': 'SAL-0001'}


def _edit_service(profile, side):
    def edit(doc, lines, root):
        # Some development profiles leave legacy demo item.kind blank. Give
        # this newly authored fixture an explicit service item classification.
        current_item = next(i for i in root.find('items')
                            if i.get('id') == lines[0].get('item_id'))
        current_item.set('kind', 'service')
        if profile == 'de-2026':
            org = root.find('organizations/organization')
            org.set('registration_kind', 'vat')
            original = next(p for p in root.find('counterparties')
                            if p.get('id') == doc.get('counterparty_id'))
            party = deepcopy(original)
            party.attrib.update(id='1002', name='Synthetic German service buyer',
                                vat_id='DE999111222', country_code='DE',
                                registration_kind='vat')
            if side == 'purchase':
                party.set('name', 'Synthetic consultancy GmbH')
            root.find('counterparties').append(party)
            item = deepcopy(root.find('items/item'))
            item.attrib.update(id='1002', sku='QA-DE-SVC', name='Synthetic consultancy service',
                               kind='service', unit_id='4', vat_rate_id='1')
            root.find('items').append(item)
            doc.set('counterparty_id', '1002')
            doc.set('supply_kind', 'services' if side == 'sale' else 'de_consultancy')
            doc.set('tax_scheme', 'ordinary')
            if side == 'purchase':
                doc.set('doc_type_id', '16')
                doc.set('number', 'EBR-0001')
                doc.set('comment', 'Retained synthetic supplier invoice')
            lines[0].set('item_id', '1002')
        elif profile == 'ie-2026':
            doc.set('supply_kind', 'ie_mgmt')
        elif profile == 'mt-2026':
            party = deepcopy(next(p for p in root.find('counterparties')
                                  if p.get('id') == doc.get('counterparty_id')))
            party.set('id', '1002'); party.set('vat_id', 'MT88888888')
            party.set('name', 'Synthetic Malta service buyer')
            party.set('country_code', 'MT')
            party.set('registration_kind', 'article10')
            party.set('vat_verified_on', '2026-10-01')
            party.set('vat_verification_reference', 'SYNTHETIC recorded registration evidence - no live service')
            root.find('counterparties').append(party)
            item = deepcopy(root.find('items/item'))
            item.set('id', '1002'); item.set('name', 'Synthetic hourly IT support')
            item.set('kind', 'service'); root.find('items').append(item)
            doc.set('counterparty_id', '1002'); doc.set('supply_kind', 'mt_it_support')
            lines[0].set('item_id', '1002')
        if side == 'sale':
            doc.set('number', FIRST_SALE_NUMBER[profile])
        # A non-integral quantity verifies native line rounding as well as a
        # non-round gross total. Every case remains a single service line.
        for line in lines[1:]:
            root.find('doc_lines').remove(line)
        del lines[1:]
        lines[0].set('quantity', '1.500')
        lines[0].set('price', '13.37')
    return edit


def _minimal_native(source, selected):
    root = ET.Element('ib', source['root'])
    for table, rows in source['tables'].items():
        node = ET.SubElement(root, table)
        for row in selected.get(table, []):
            out = ET.SubElement(node, 'document' if table == 'documents' else 'row')
            for key, value in row.items():
                if isinstance(value, bool): value = '1' if value else '0'
                out.set(key, str(value))
    return ET.tostring(root, encoding='utf-8', xml_declaration=True)


def service_snapshot(checker: Path, folder: Path, profile: str, side: str = 'sale') -> dict:
    """Return a minimal native exact service posting snapshot with original IDs.

    `folder` is a caller-owned disposable directory. The returned shape is the
    `schema.parse_native` snapshot expected by the normalized Appwrite fixture.
    """
    if profile not in PROFILES:
        raise ValueError(f'unsupported service profile: {profile}')
    if side not in ('sale', 'purchase'):
        raise ValueError(f'unsupported service side: {side}')
    folder = Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    date = '2026-01-01' if profile == 'de-2026' and side == 'purchase' else '2027-01-01'
    tree = ET.parse(APP / 'share/configurations' / profile / 'demo.xml')
    if profile in ('de-2026', 'mt-2026'):
        org = tree.find('organizations/organization')
        org.set('vat_verified_on', '2026-10-01')
        org.set('registration_kind', 'article10' if profile == 'mt-2026' else 'vat')
        if profile == 'mt-2026':
            org.set('vat_verification_reference', 'SYNTHETIC recorded registration evidence - no live service')
    if side == 'sale':
        # The new book contains a single issued invoice. Preserve an unposted
        # template for probe() without reserving any earlier invoice numbers.
        source_doc = next(d for d in tree.findall('documents/document') if d.get('doc_type_id') == str(DOC_TYPES[profile]['sale']))
        source_id = source_doc.get('id')
        source_doc.set('posted', '0')
        source_doc.set('number', 'TEMPLATE-' + source_id)
        documents = tree.find('documents')
        for row in list(documents):
            if row is not source_doc:
                documents.remove(row)
        for row in list(tree.find('doc_lines')):
            if row.get('document_id') != source_id:
                tree.find('doc_lines').remove(row)
        for table in ('entries', 'posting_revisions', 'revision_entries', 'revision_lines',
                      'vat_book', 'journal_rows', 'period_locks', 'issued_originals',
                      'issued_original_chunks', 'supplier_originals', 'supplier_original_chunks'):
            node = tree.find(table)
            if node is not None:
                node.clear()
    source = folder / (profile + '-template.xml')
    tree.write(source, encoding='utf-8', xml_declaration=True)
    source_side = 'purchase' if side == 'purchase' and profile != 'de-2026' else 'sale'
    stats, witness = probe(Path(checker).resolve(), folder, profile, date,
                           'native-service-' + side, edit=_edit_service(profile, side),
                           source=source_side, base_book=source, export_name='posted.xml')
    if stats['posted'] != 1 or stats['exact_entries'] < 2:
        raise AssertionError((profile, stats))
    if side == 'sale' and profile in ('gb-2026', 'ie-2026', 'mt-2026') and stats['printed'] != 1:
        raise AssertionError((profile, side, stats))
    if profile == 'de-2026' and side == 'sale' and \
       (stats['required_form'] != 9 or stats['default_outputs'] != 1):
        raise AssertionError((profile, side, stats))
    parsed = schema.parse_native((witness / 'posted.xml').read_bytes())
    docs = [r for r in parsed['tables']['documents'] if r['id'] == 1001]
    if len(docs) != 1 or not docs[0]['posted'] or not docs[0]['exact_money']:
        raise AssertionError((profile, docs))
    doc = docs[0]
    if doc['doc_type_id'] != DOC_TYPES[profile][side]:
        raise AssertionError((profile, side, doc['doc_type_id']))
    expected_net, expected_vat, expected_total = EXPECTED[profile]
    if (doc['amount_minor'], doc['vat_minor'], doc['total_minor']) != \
       (expected_net, expected_vat, expected_total):
        raise AssertionError((profile, side, doc))
    tables = {name: [] for name in parsed['tables']}
    tables['documents'] = docs
    tables['doc_lines'] = [r for r in parsed['tables']['doc_lines'] if r['document_id'] == doc['id']]
    tables['entries'] = [r for r in parsed['tables']['entries'] if r['document_id'] == doc['id']]
    revisions = [r for r in parsed['tables']['posting_revisions'] if r['document_id'] == doc['id']]
    if len(revisions) != 1 or revisions[0]['action'] != 'post' or not revisions[0]['exact_money']:
        raise AssertionError((profile, revisions))
    revision = revisions[0]
    tables['posting_revisions'] = revisions
    tables['revision_lines'] = [r for r in parsed['tables']['revision_lines'] if r['revision_id'] == revision['id']]
    tables['revision_entries'] = [r for r in parsed['tables']['revision_entries'] if r['revision_id'] == revision['id']]
    for table, master_id in (('organizations', None), ('counterparties', doc['counterparty_id'])):
        rows = parsed['tables'][table]
        tables[table] = rows if master_id is None else [r for r in rows if r['id'] == master_id]
    item_ids = {r['item_id'] for r in tables['doc_lines']}
    tables['items'] = [r for r in parsed['tables']['items'] if r['id'] in item_ids]
    expected_supply = {'de-2026': 'services' if side == 'sale' else 'de_consultancy', 'gb-2026': 'services',
                       'ie-2026': 'ie_mgmt', 'mt-2026': 'mt_it_support'}[profile]
    if len(tables['doc_lines']) != 1 or doc['supply_kind'] != expected_supply:
        raise AssertionError((profile, tables['doc_lines'], tables['items']))
    if sum(r['amount_minor'] for r in tables['doc_lines']) != doc['amount_minor'] or \
       sum(r['vat_minor'] for r in tables['doc_lines']) != doc['vat_minor'] or \
       sum(r['total_minor'] for r in tables['doc_lines']) != doc['total_minor']:
        raise AssertionError((profile, doc, tables['doc_lines']))
    if sum(r['amount_minor'] for r in tables['entries']) != doc['total_minor']:
        raise AssertionError((profile, doc, tables['entries']))
    if sum(r['amount_minor'] for r in tables['revision_entries']) != doc['total_minor']:
        raise AssertionError((profile, revision, tables['revision_entries']))
    actual_pairs = {(r['debit_id'], r['credit_id']) for r in tables['entries']}
    if not POSTING_PAIRS[profile][side].issubset(actual_pairs):
        raise AssertionError((profile, side, actual_pairs))
    if sorted(r['amount_minor'] for r in tables['entries']) != \
       sorted(r['amount_minor'] for r in tables['revision_entries']):
        raise AssertionError((profile, tables['entries'], tables['revision_entries']))
    if len(tables['revision_lines']) != 1 or \
       tables['revision_lines'][0]['source_line_id'] != tables['doc_lines'][0]['id']:
        raise AssertionError((profile, tables['doc_lines'], tables['revision_lines']))
    minimal_xml = _minimal_native(parsed, tables)
    snapshot = schema.parse_native(minimal_xml)
    if snapshot['root'] != parsed['root']:
        raise AssertionError((snapshot['root'], parsed['root']))
    if any(len(snapshot['tables'][name]) != len(tables.get(name, []))
           for name in snapshot['tables']):
        raise AssertionError('filtered native snapshot contains unexpected rows')
    return snapshot


def verify_tax_report(runner: Path, profile: str, side: str, snapshot: dict) -> None:
    """Reconcile a minimal native posting and repeat its read-only report."""
    from tempfile import TemporaryDirectory
    from exact_tax_reconciliation_test import check, oracle, review

    if profile not in PROFILES or side not in ('sale', 'purchase'):
        raise ValueError((profile, side))
    with TemporaryDirectory(prefix='ledger-service-tax-') as directory:
        folder = Path(directory)
        xml = folder / 'posted.xml'
        xml.write_bytes(_minimal_native(snapshot, snapshot['tables']))
        doc, values, total, revision_id = oracle(xml)
        period = doc.get('tax_date')
        result = review(runner, folder / 'report', xml, profile, period, period)
        if result['omissions']:
            raise AssertionError((profile, side, result['omissions']))
        check(result, doc, values, total, revision_id,
              1 if side == 'sale' else 2, True, True)
