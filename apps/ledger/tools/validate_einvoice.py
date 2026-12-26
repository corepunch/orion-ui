#!/usr/bin/env python3
"""Validate an emitted UBL invoice or credit note using official XSD and CEN rules.

Install developer dependencies: python3 -m pip install lxml saxonche
See docs/invoice-forms-audit.md for official artefacts and the pinned release.
This is a release/QA tool, not a claim of XRechnung or filing certification.
"""
import argparse
from pathlib import Path
import sys


UBL='urn:oasis:names:specification:ubl:schema:xsd:'
NAMESPACES={'cbc':UBL+'CommonBasicComponents-2','cac':UBL+'CommonAggregateComponents-2'}


def validate_de_full_credit(credit, invoice):
    """Additional comparison for Ledger's exact single-line full-credit candidate only."""
    credit_root, invoice_root = credit.getroot(), invoice.getroot()
    if credit_root.tag != f'{{{UBL}CreditNote-2}}CreditNote' or invoice_root.tag != f'{{{UBL}Invoice-2}}Invoice':
        raise ValueError('Expected a UBL CreditNote and its original UBL Invoice')
    if credit.docinfo.doctype or invoice.docinfo.doctype:
        raise ValueError('DTDs are not allowed')

    def one(root, path):
        matches = root.xpath(path, namespaces=NAMESPACES)
        if len(matches) != 1 or not str(matches[0]).strip():
            raise ValueError(f'Expected exactly one value for {path}')
        return str(matches[0])

    def content(root, path):
        return one(root,path+'/text()')

    def match(a,b):
        if content(credit_root,a) != content(invoice_root,b):
            raise ValueError(f'Original and credit disagree at {a}')

    reference='cac:BillingReference/cac:InvoiceDocumentReference'
    match(reference+'/cbc:ID','cbc:ID')
    match(reference+'/cbc:IssueDate','cbc:IssueDate')
    match('cbc:DocumentCurrencyCode','cbc:DocumentCurrencyCode')
    if content(credit_root,'cbc:CreditNoteTypeCode') != '381':
        raise ValueError('Ledger requires supplier CreditNote type 381')
    if content(credit_root,'cbc:ID') == content(invoice_root,'cbc:ID'):
        raise ValueError('Credit note number must differ from the original invoice')
    if content(credit_root,'cbc:IssueDate') < content(invoice_root,'cbc:IssueDate'):
        raise ValueError('Credit note date precedes the original invoice')
    for role in ('AccountingSupplierParty','AccountingCustomerParty'):
        party=f'cac:{role}/cac:Party'
        for field in ('cac:PartyLegalEntity/cbc:RegistrationName','cac:PostalAddress/cbc:StreetName',
                      'cac:PostalAddress/cac:Country/cbc:IdentificationCode'):
            match(f'{party}/{field}',f'{party}/{field}')
    for path in ('cac:TaxTotal/cbc:TaxAmount','cac:TaxTotal/cac:TaxSubtotal/cbc:TaxableAmount',
                 'cac:TaxTotal/cac:TaxSubtotal/cbc:TaxAmount','cac:TaxTotal/cac:TaxSubtotal/cac:TaxCategory/cbc:Percent',
                 'cac:LegalMonetaryTotal/cbc:LineExtensionAmount','cac:LegalMonetaryTotal/cbc:TaxExclusiveAmount',
                 'cac:LegalMonetaryTotal/cbc:TaxInclusiveAmount','cac:LegalMonetaryTotal/cbc:PayableAmount'):
        match(path,path)
    match('cac:CreditNoteLine/cbc:CreditedQuantity','cac:InvoiceLine/cbc:InvoicedQuantity')
    if one(credit_root,'cac:CreditNoteLine/cbc:CreditedQuantity/@unitCode') != 'HUR' or one(invoice_root,'cac:InvoiceLine/cbc:InvoicedQuantity/@unitCode') != 'HUR':
        raise ValueError('This reviewed full credit is restricted to hourly services')
    for path in ('cbc:LineExtensionAmount','cac:Item/cbc:Name','cac:Price/cbc:PriceAmount'):
        match(f'cac:CreditNoteLine/{path}',f'cac:InvoiceLine/{path}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('invoice', type=Path)
    parser.add_argument('--xsd', required=True, type=Path, help='OASIS UBL-Invoice-2.1.xsd or UBL-CreditNote-2.1.xsd')
    parser.add_argument('--rules', required=True, type=Path, help='CEN EN16931-UBL-validation.xslt')
    parser.add_argument('--credit-source', type=Path, help='For a Ledger full credit, compare against this original UBL invoice')
    parser.add_argument('--report', type=Path, help='Optional full SVRL output')
    args = parser.parse_args()
    try:
        from lxml import etree
        from saxonche import PySaxonProcessor
    except ImportError as error:
        parser.error(f'{error}; install the documented developer dependencies')
    try:
        xml_parser = etree.XMLParser(resolve_entities=False, no_network=True)
        schema = etree.XMLSchema(etree.parse(str(args.xsd), xml_parser))
        document = etree.parse(str(args.invoice), xml_parser)
        if document.docinfo.doctype:
            raise ValueError('DTDs are not allowed')
        schema.assertValid(document)
        with PySaxonProcessor(license=False) as processor:
            compiled = processor.new_xslt30_processor().compile_stylesheet(stylesheet_file=str(args.rules.resolve()))
            report = compiled.transform_to_string(source_file=str(args.invoice.resolve()))
        result = etree.fromstring(report.encode(), xml_parser)
        failures = result.xpath('//*[local-name()="failed-assert"]')
        if args.report:
            args.report.write_text(report, encoding='utf-8')
        for failure in failures:
            print(f'{failure.get("id")}: {" ".join("".join(failure.itertext()).split())}', file=sys.stderr)
        if failures:
            return 1
        if args.credit_source:
            validate_de_full_credit(document,etree.parse(str(args.credit_source), xml_parser))
            print('Source reference, parties, line and exact amounts match the original')
    except Exception as error:
        print(f'Invoice validation failed: {error}', file=sys.stderr)
        return 1
    print(f'{args.invoice}: OASIS UBL 2.1 XSD valid; no CEN EN16931 failed assertions')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
