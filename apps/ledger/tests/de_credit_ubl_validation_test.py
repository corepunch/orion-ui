"""Reproduce the external checks on native synthetic German UBL issue evidence."""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
NS = {
    'cbc': 'urn:oasis:names:specification:ubl:schema:xsd:CommonBasicComponents-2',
    'cac': 'urn:oasis:names:specification:ubl:schema:xsd:CommonAggregateComponents-2',
}


def run(args):
    tool = ROOT / 'tools' / 'validate_einvoice.py'

    def validate(file, schema, source=None, expect=None):
        cmd = [sys.executable, '-B', str(tool), str(file), '--xsd', str(schema), '--rules', str(args.rules)]
        if source:
            cmd.extend(['--credit-source', str(source)])
        p = subprocess.run(cmd, check=False, capture_output=True, text=True)
        if expect:
            assert p.returncode != 0 and expect in p.stderr, (p.returncode, p.stdout, p.stderr)
        else:
            assert p.returncode == 0, (p.returncode, p.stdout, p.stderr)
            print(p.stdout.strip())

    invoice_xsd = args.ubl_schema_dir / 'UBL-Invoice-2.1.xsd'
    credit_xsd = args.ubl_schema_dir / 'UBL-CreditNote-2.1.xsd'
    validate(args.invoice, invoice_xsd)
    validate(args.credit, credit_xsd, args.invoice)
    with tempfile.TemporaryDirectory(prefix='ledger-de-credit-check-') as tmp:
        tmp = Path(tmp)

        doc = ET.parse(args.credit)
        doc.find('cac:LegalMonetaryTotal/cbc:PayableAmount', NS).text = '319.21'
        changed = tmp / 'corrupt-payable.xml'
        doc.write(changed, encoding='utf-8', xml_declaration=True)
        validate(changed, credit_xsd, args.invoice, expect='BR-CO-16')

        doc = ET.parse(args.credit)
        doc.find('cac:BillingReference/cac:InvoiceDocumentReference/cbc:ID', NS).text = 'OTHER-INVOICE'
        wrong = tmp / 'wrong-preceding-invoice.xml'
        doc.write(wrong, encoding='utf-8', xml_declaration=True)
        validate(wrong, credit_xsd, args.invoice, expect='Original and credit disagree')

        doc = ET.parse(args.credit)
        doc.getroot().remove(doc.find('cac:BillingReference', NS))
        unlinked = tmp / 'missing-preceding-invoice.xml'
        doc.write(unlinked, encoding='utf-8', xml_declaration=True)
        validate(unlinked, credit_xsd, args.invoice, expect='Expected exactly one value for cac:BillingReference')

        doc = ET.parse(args.credit)
        doc.find('cac:CreditNoteLine/cbc:CreditedQuantity', NS).set('unitCode', 'PK')
        unit = tmp / 'invalid-un-ece-unit.xml'
        doc.write(unit, encoding='utf-8', xml_declaration=True)
        validate(unit, credit_xsd, args.invoice, expect='BR-CL-23')

    print('Four negative checks: payable arithmetic, wrong link, missing link, invalid unit code.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--invoice', required=True, type=Path)
    parser.add_argument('--credit', required=True, type=Path)
    parser.add_argument('--ubl-schema-dir', required=True, type=Path)
    parser.add_argument('--rules', required=True, type=Path)
    run(parser.parse_args())
