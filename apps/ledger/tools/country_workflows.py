"""Generate product coverage, not tax advice. No network, next-year extrapolation or data writes.

Country rates, dates, source IDs/URLs, forms, and document types are read from
the canonical data-only country configurations; this module owns only the
cross-country equivalence, test links and known limitations.
"""
import argparse
import difflib
import hashlib
import json
import re
import xml.etree.ElementTree as ET
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
import country_data
APP=Path(__file__).resolve().parents[1]
COUNTRIES=('ru','de','gb','ie','nz','mt')
NAMES=('Russia (internal reference)','Germany','United Kingdom','Ireland','New Zealand','Malta')
KINDS={'tested':'A named synthetic/native test exercises the stated subset. Not certification.',
       'authored':'A country definition exists; the mapped legal/business workflow is not independently proved.',
       'shared':'Shared engine behavior only, not a local document or statutory workflow.',
       'gap':'No verified local workflow for the stated purpose.'}
# Row: stable ID, display title and relevant source categories. Countries without
# a specific entry inherit an explicit gap, never a guess based on a tax rate.
ROWS=[
 ('service','Domestic service purchase / sale','vat invoice'),
 ('goods','Goods purchase / sale and cost','accounts vat'),
 ('expenses','Expense / employee advance','accounts cash'),
 ('cash','Cash receipt / disbursement','cash forms'),
 ('bank','Bank receipts / supplier payments','cash'),
 ('journal','Opening balances / manual journal','accounts'),
 ('advances','Advance VAT / deposit and settlement','vat invoice'),
 ('corrections','Returns / credit and original invoice','vat invoice'),
 ('stock','Warehouse / reserved stock movement','accounts'),
 ('assets','Asset acquisition / depreciation','assets'),
 ('fx','Foreign currency / exchange','accounts'),
 ('payroll','Payroll accrual / payout','payroll'),
 ('tax_settlement','Tax settlements / prepayments','tax vat'),
 ('close','Period close / immutable lock','accounts reporting'),
 ('balances','Trial balance / journal reports','reporting accounts'),
 ('aging','Customer/supplier aging','accounts'),
 ('invoice','Outgoing invoice / evidence form','invoice vat forms registration'),
 ('tax_report','VAT/GST working papers / return','vat reporting'),
 ('filing','Statutory e-filing / delivery','vat reporting'),
]
# status, actual country document codes, actual form IDs, independently
# identifiable regression references, and the precise product boundary.
def item(status,docs='',forms=(),tests=(),detail=''):
    return (status,docs.split(),list(forms),list(tests),detail)
CORE='tests/ledger_test.c:'
Y='tests/year_boundary_test.py'
EVIDENCE={c:{} for c in COUNTRIES}
def put(codes,key,*args):
    for c in codes.split(): EVIDENCE[c][key]=item(*args)
put('ru','service','authored','services sale_services',(),(),'Separate bought/sold service types; no asserted 2027 statutory issue.')
put('de','service','tested','expense_invoice consultancy_purchase outgoing_invoice',(1,9),(CORE+'test_de_2026','tests/de_structured_invoice_test.py','tests/exact_tax_reconciliation_test.py'),'Legacy expense remains supported. Separate exact entry records verified domestic 19% hourly consultancy, not originals or filing; domestic structured sales are separately tested.')
reviewed={'gb':('ordinary VAT-registered B2B standard service (GBP)',Y),
          'ie':('explicit domestic management consultancy (EUR)',Y),
          'nz':('registered domestic supplier information; amount thresholds, not a mandatory invoice','tests/nz_supply_info_test.py'),
          'mt':('private Article 10 on-site hourly software support (EUR), not fiscal receipts','tests/mt_art10_test.py')}
for c,(scope,test) in reviewed.items():
    frm=3 if c=='nz' else 1
    put(c,'service','tested','purchase sale',(frm,),(test,'tests/country_provider_reference.py'),'Same-day supported 2027 purchase and sale: '+scope+'.')
    put(c,'invoice','tested','sale',(frm,),(test,),'Actual local output: '+scope+'. Incoming does not authorize self-billing.')
put('gb','service','tested','purchase sale',(1,),(Y,'tests/country_provider_reference.py','tests/gb_completed_service_test.py'),'Same-day purchase and sale; outgoing only: explicitly recorded completed service with confirmed actual issue, no advance/election and verified UK 14-day tax point.')
put('gb','invoice','tested','sale',(1,),(Y,'tests/gb_completed_service_test.py'),'Full GBP invoice: supply, delivered issue and validated tax point shown separately. VAT working book by tax date; journal by booking date. No proof of transmission or statutory return.')
put('ie','service','tested','purchase sale',(1,),(Y,'tests/country_provider_reference.py','tests/ie_table_meal_test.py'),'Management consultancy purchase/sale; separate outgoing food-only table-service invoice at dated 13.5%/9%. No hospitality input deduction.')
put('ie','invoice','tested','sale',(1,),(Y,'tests/ie_table_meal_test.py'),'Full itemized EUR invoice; qualifying in-house served meal only, versioned June/July rate and historical reprint. No drinks, takeaway, bundles or amended invoice.')
put('ru','goods','tested','receipt sale',(),(CORE+'test_cost_of_sales',CORE+'test_local_exact_trade'),'Synthetic receipt, sale, exact stock cost when an exact basis exists; no universal inventory valuation.')
put('de','goods','tested','incoming_invoice outgoing_invoice',(),(CORE+'test_de_2026',CORE+'test_local_exact_trade'),'Synthetic 7% and 19% account mapping; product eligibility must be established separately.')
put('ru','expenses','authored','advance_report cash_to_employee',(),(),'Authored staff cash/advance report, not a verified full expense-policies system.')
put('de','expenses','tested','expense_invoice',(),(CORE+'test_de_2026',),'Fixture service expense retains its own expense account; employee expense and allowances not qualified.')
put('ru','cash','tested','cash_in cash_out cash_from_bank cash_to_employee',(4,5,7,10),(CORE+'test_cash_book',),'Cash movements and national templates; signatures/complete statutory records not proved.')
put('de','cash','authored','cash_in cash_out',(2,4),(),'Receipt and cash-book templates; fiscal hardware/GoBD completeness not established.')
put('ru','bank','authored','bank_in bank_out tax_payment',(6,9),(),'Domestic postings/templates, not verified bank-ready transfers.')
put('de','bank','tested','bank_in_allocated bank_in bank_out',(11,),('tests/ledger_aging_test.c:test_de_allocated_bank_receipt','tests/de_bank_aging_native.lua','tests/ledger_camt053_test.c','tests/review_camt053_desktop.py','tests/ledger_management_report_test.c:bank_report_country'),'Local 2027 EUR customer receipts for already-issued exact 19% domestic B2B service invoices only. Verified partial/full allocation, reversal, four age cutoffs and reopen. Legacy bank forms stay unchanged. Internal exact Bank Ledger for domestic 1200, actual native receipt/reversal and v11 non-live readback. No exact supplier/cash allocation, bank submission or cloud payment write. Read-only camt.053.001.08 checks all local allocated receipts and balances against retained bank postings for full days. R1 supports one domestic IBAN and statement arithmetic only.')
bank_tests=('tests/ledger_aging_test.c:test_exact_bank_country','tests/ledger_management_report_test.c:bank_report_country')
bank_scope='2027 local exact bank receipts and supplier payments use the reviewed country service workflow and profile currency (IE management consultancy/EUR, NZ registered domestic taxable-supply information/NZD, Malta Article 10 hourly IT support/EUR). Irish served-meal workflows are excluded. Native cases cover partial allocation and remainder, wrong counterparty, duplicate source, overpayment by 0.01, FX, closed period, reversal/cancellation, and save/reopen. A reversal releases an allocation from the reversal posting date; any replacement applies only from its own posting date. Source IDs remain reserved after reversal. Internal exact Bank Ledger for domestic 1000, actual native receipt/payment/reversal and v11 non-live readback. Existing 2026 receipt/payment documents remain unchanged; cloud providers do not accept these local bank-evidence rows.'
put('nz','bank','tested','bank_in bank_out receipt payment',(7,),bank_tests,bank_scope)
put('ie mt','bank','tested','bank_in bank_out receipt payment',(7,),bank_tests+('tests/ledger_camt053_test.c','tests/review_camt053_desktop.py'),
    bank_scope+' Read-only camt.053.001.08 preview checks the domestic EUR IBAN and booked statement arithmetic on synthetic files. Local comparison checks all receipts, payments and balances against retained postings for full days. R1 supports one domestic IBAN and statement arithmetic only.')
put('gb','bank','tested','bank_in bank_out receipt payment',(7,),('tests/ledger_aging_test.c:test_exact_bank','tests/exact_bank_native.lua','tests/ledger_camt053_test.c','tests/review_camt053_desktop.py','tests/ledger_management_report_test.c:bank_report_country'),'2027 local exact GBP bank receipts and supplier payments use only the reviewed domestic service workflow. The native fixture checks durable partial allocations, duplicate source rejection, closed-period handling, and save/reopen; aging applies a reversal and replacement from their respective posting dates. Internal exact Bank Ledger for domestic 1000, actual native receipt/payment/reversal and v11 non-live readback. The 2026 legacy receipt/payment types retain their original dated workflow; cloud providers do not accept these local bank-evidence rows. Separate camt.053.001.08 read-only file preview of an own GBP/GB IBAN checks all local receipts, payments and balances against retained postings for full days. R1 supports one domestic IBAN and statement arithmetic only.')
put('ru','journal','tested','opening operation',(),(CORE+'test_manual_operation',),'Manual entries; fixtures are not a reconciled external 1C cutover.')
put('de','journal','authored','opening journal',(),(),'Separate opening and journal types; no accounting migration opinion.')
put('gb ie nz mt','journal','authored','operation',(),(),'Manual journal only; no dedicated opening-balance workflow.')
put('ru','advances','shared','',(),(CORE+'test_settlement',),'Settlement data exists. The statutory advance-VAT and adjustment-invoice sequence is incomplete.')
put('ru','corrections','tested','return_to_supplier return_from_customer',(),('tests/ledger_home_settlements_test.c',CORE+'test_exact_correction_countries'),'Synthetic returns and linked accounting reversals; not legal electronic correction issuance.')
put('de','corrections','tested','outgoing_invoice journal',(9,10),(CORE+'test_de_preview_structured_credit','tests/de_credit_ubl_validation_test.py'),'Internal native proof of full unpaid 2027 EUR 19% single hourly B2B service reduction, with separate EN 16931 UBL 381 and verified original/inverse. Cloud issuance remains unsupported.')
put('gb','corrections','tested','sale operation',(1,3),(CORE+'test_gb_issued_offset_credit',),'Internal native VAT credit-note proof (cloud issuance unsupported) for a genuine agreed full reduction offset against an unpaid domestic service invoice. Original exact GBP/rate retained; no partial credit, refund, bad debt or filing.')
put('nz','corrections','tested','sale operation',(3,4),(CORE+'test_nz_issued_supply_correction',),'Internal native proof (cloud issuance unsupported): wholly unpaid domestic service cancellation with original taxable supply information retained and one exact failure-closed correction archive. No partial correction, refund or filing.')
put('ie','corrections','tested','sale operation',(1,3),(CORE+'test_ie_issued_consultancy_credit','tests/ie_classification_audit.lua'),'Internal native proof (cloud issuance unsupported): exact full unpaid management-consultancy credit after a real reduction, with linked original and Revenue deadline. Food-only historical rate/reference review does not permit credit issuance for meals. No refunds or filing.')
put('mt','corrections','tested','sale operation',(1,3),(CORE+'test_mt_issued_sequential_credit',),'Internal native proof (cloud issuance unsupported): wholly unpaid Article 10 on-site software-support credit. Original bytes and exact EUR VAT remain retained; one separate contiguous transactional credit-note series. No refund, partial credit or external filing.')
put('ru','stock','tested','receipt sale writeoff',(),('tests/ledger_stock_test.c',),'Native reserve, transfers, partial/multi-line fulfillment; pooled vs location costs remain distinct.')
put('de','stock','shared','incoming_invoice outgoing_invoice',(),(CORE+'test_local_exact_trade',),'Shared exact-trade fixture; no independent country warehouse policy signoff.')
put('ru','assets','tested','equipment commissioning closing',(),(CORE+'test_fixed_assets',),'Fixture asset register/acquisition/depreciation, not full tax-accounting reconciliation.')
put('de','assets','authored','asset_in closing',(),(),'Asset acquisition and close rule exist; useful life and special allowances require independent validation.')
put('ru','fx','tested','currency_out import',(),(CORE+'test_currency',),'Foreign-amount fixture; exact local-trade path is not a general FX/tax solution.')
put('ru','payroll','tested','payroll payout',(8,),(CORE+'test_ru_2026','tests/ledger_payroll_window_test.c'),'Reviewed 2025–2026 payroll window, sample withholding/contributions and monthly allowance behavior; not a complete approved payroll or filing.')
put('de','payroll','tested','payroll payout',(3,),(CORE+'test_de_2026','tests/ledger_payroll_window_test.c'),'Reviewed 2025–2026 payroll window and selected tariff/insurance examples; not BMF PAP-certified wages or payroll filing.')
put('ru','tax_settlement','authored','vat_deduction tax_payment',(9,),(),'Domestic deduction and payment templates; no bank filing or automatic reconciliation.')
put('de','tax_settlement','authored','vat_prepayment',(),(),'VAT prepayment posting; no ELSTER submission.')
put('ru','close','tested','closing',(),(CORE+'test_month_closing',CORE+'test_closed_period',),'Fixture close/locking; no independently signed year-end.')
put('de','close','authored','closing',(),(),'Two authored closing rules; no complete annual financial statements.')
put('gb ie nz mt','close','shared','',(),(),'Shared period-lock concept; no local close-rule set.')
put('ru','balances','tested','',(14,15),(CORE+'test_unpost_and_trial_balance',),'Native trial balance/journal; no independent 1C financial cutover.')
put('de','balances','tested','',(5,7,8,12,13),(CORE+'test_de_2026','tests/ledger_management_report_test.c:bank_report_country','tests/service_export_evidence.py'),'Existing journal, balance and DATEV-format export. Internal exact Trial Balance and General Journal from posted evidence in EUR. The recovered synthetic sale and purchase reconcile by account and revision. Native tests cover cutoffs, reversal and refusal of inconsistent evidence. Third-party import and statutory reporting remain unqualified.')
put('gb ie mt','balances','tested','',(5,6),('tests/ledger_management_report_test.c','tests/appwrite_management_report_native.py','tests/service_export_evidence.py'),'Internal Trial Balance and General Journal HTML from current exact posted evidence, booking period, opening/turnover/closing, closed-period and later reversal, draft exclusion; session-only period selection (native OK/Cancel and no persistence request), actual native v11 typed mock-cloud committed reopen. Missing or inconsistent evidence, legacy amounts, unsupported FX or non-neutral source metadata refused. Synthetic R1 sale and purchase snapshots reconcile by account and revision after recovery. Statutory statements, filing and production cloud remain unqualified.')
put('nz','balances','tested','',(5,6),('tests/ledger_management_report_test.c','tests/appwrite_management_report_native.py'),'Internal Trial Balance and General Journal HTML from current exact posted evidence, booking period, opening/turnover/closing, closed-period and later reversal, draft exclusion; session-only period selection (native OK/Cancel and no persistence request), actual native v11 typed mock-cloud committed reopen. Missing or inconsistent evidence, legacy amounts, unsupported FX or non-neutral source metadata refused. Not statutory financial statements or filing; NZ proof is an explicitly non-live native/typed fixture with ordinary cloud seed/open denied before storage I/O; no IRD approval or live cloud qualification.')
put('ru','aging','shared','',(),(CORE+'test_settlement','tests/ledger_home_settlements_test.c'),'Settlements and dashboard balances; not a validated aging-by-due-date report.')
put('de','aging','tested','',(),('tests/ledger_aging_test.c:test_country','tests/aging_native.lua','tests/de_bank_aging_native.lua'),'Read-only exact local-currency GL aging by booking date. Verified 2027 customer bank allocations and reversals are invoice-specific; supplier and unattributed offsets, missing due dates, legacy or foreign money remain qualified, bounded or refused. No assumed invoice allocation.')
put('gb ie nz mt','aging','tested','',(),('tests/ledger_aging_test.c:test_exact_bank_country','tests/bank_aging_native.lua','tests/bank_aging_integrity_native.lua'),'Read-only aging uses exact local-currency amounts and the booking-date cutoff. Verified bank allocations affect only from their posting date; reversals release them from the reversal date and replacement payments apply from their own posting date. Unidentified due dates and unattributed offsets remain explicit ranges; missing or inconsistent allocation/reversal evidence blocks the party row without exposing totals. This is tested product behavior, not certification.')
put('ru','invoice','tested','sale',(1,2,3),(CORE+'test_invoice_requirements',Y),'2026 native invoice and UPD checks; no future statutory output inferred from posting.')
put('de','invoice','tested','outgoing_invoice',(1,9),('tests/de_structured_invoice_test.py',),'2026 printable and explicitly eligible 2027 structured domestic UBL; no approved transport/CIUS coverage claim.')
put('ru','tax_report','tested','',(11,12,13),(CORE+'test_ru_2026',),'Purchase/sales books and VAT summary are working papers, not complete statutory returns.')
put('de','tax_report','tested','',(6,),('tests/exact_tax_reconciliation_test.py','tests/tax_native.lua'),'Existing summary form retained; tested evidence is the restricted exact-line/GL review recipe, including domestic mixed rates and explicit omissions. No submitted UStVA or filing total.')
put('gb ie nz mt','tax_report','tested','',(2,),('tests/exact_tax_reconciliation_test.py','tests/tax_native.lua'),'Existing generic form retained; tested evidence is the exact domestic invoice review recipe with original posting evidence, stored rate IDs and tax/booking periods. Explicit unresolved legacy, corrections, FX and other tax-account movements; not statutory return.')
GAPS={
 'goods':'Four-country service scope excludes stock goods and their VAT treatment.',
 'expenses':'No verified local employee-expense or advance-report workflow.',
 'cash':'No localized cash-register or fiscal receipt workflow.',
 'advances':'No verified local advance-VAT or deposit correction workflow.',
 'corrections':'No verified country-specific credit-note issuance.',
 'stock':'No qualified local stock transaction/valuation workflow.',
 'assets':'No verified local asset/depreciation workflow.',
 'fx':'Foreign-currency invoicing and tax translation not covered.',
 'payroll':'No verified local payroll computation, statement or filing.',
 'tax_settlement':'No tax settlement document or approved payment workflow.',
 'aging':'No documented, tested local receivable/payable aging report.',
 'filing':'No verified production filing or approved e-delivery route.',
}
DETAIL='No mapped local workflow with evidence.'

def evidence_ref(ref):
    path,_,symbol=ref.partition(':')
    p=APP/path
    if not p.is_file():raise ValueError('missing evidence: '+ref)
    if symbol and ('static void '+symbol+'(') not in p.read_text():raise ValueError('missing test: '+ref)
    return ref

def fingerprint(obj):
    body=json.dumps(obj,ensure_ascii=False,sort_keys=True,separators=(',',':')).encode('utf-8')
    return hashlib.sha256(body).hexdigest()

def changes(previous,current):
    def lines(d):return json.dumps(d,ensure_ascii=False,indent=2,sort_keys=True).splitlines(keepends=True)
    return ''.join(difflib.unified_diff(lines(previous),lines(current),fromfile='previous snapshot',tofile='current snapshot'))

def active_profiles(config_dir):
    # The catalog is the same resource that the actual welcome selector uses.
    # A new country must be classified before publishing this matrix.
    by_country={}
    catalog=ET.parse(config_dir/'index.xml').getroot()
    for node in catalog.findall('./configurations/configuration'):
        code=node.attrib.get('code','')
        match=re.fullmatch(r'([a-z]{2})-[a-zA-Z0-9][a-zA-Z0-9_-]*',code)
        if not match or match[1] not in COUNTRIES:
            raise ValueError('unmapped active country: '+code)
        c=match[1]
        if c in by_country:raise ValueError('multiple active profiles mapped to '+c)
        by_country[c]=code
    if set(by_country)!=set(COUNTRIES):raise ValueError('active country missing from catalog or matrix')
    return by_country

def snapshot(config_dir=None):
    if config_dir is None:config_dir=APP/'share/configurations'
    profiles=active_profiles(config_dir)
    result={'format':1,'scope':'Product capability, not independent legal/commercial approval','countries':{}}
    counts=('accounts','doc_types','print_forms','closing_rules','balance_rules','payroll_taxes')
    for c,name in zip(COUNTRIES,NAMES):
        cfg=profiles[c];p=config_dir/cfg;data=country_data.read_country(p/'configuration.lua')
        if [r.get('code') for r in data['settings']]!=[cfg]:raise ValueError('catalog/config identity differs: '+cfg)
        docs={r['code']:r for r in data['doc_types']}; forms={r['id']:r for r in data['print_forms']}
        for f in forms.values():
            if not (p/'print'/f['template']).is_file():raise ValueError('missing form '+cfg+':'+f['template'])
        scopes=[]
        for key,title,areas in ROWS:
            status,dc,fs,tests,detail=EVIDENCE[c].get(key,item('gap',detail=GAPS.get(key,DETAIL)))
            if status not in KINDS or any(d not in docs for d in dc) or any(f not in forms for f in fs):
                raise ValueError('bad mapping '+cfg+':'+key)
            scopes.append({'id':key,'title':title,'status':status,'documents':dc,'forms':fs,
               'tests':[evidence_ref(t) for t in tests],'scope':detail,
               'relevant_source_ids':[r['id'] for r in data.get('regulations',[]) if r.get('area') in areas.split()]})
        imports=data['import_options']
        if len(imports)!=1 or imports[0]['id']!=1:raise ValueError('invalid import policy '+cfg)
        inputs={k:bool(imports[0][k]) for k in ('enterprise_data_xml','onecd_file','onecd_stage_xml','unf_odata_catalogs','camt053_v08_preview')}
        if inputs['camt053_v08_preview']!=(cfg in ('de-2026','gb-2026','ie-2026','mt-2026')):raise ValueError('unqualified bank preview policy '+cfg)
        entry={'profile':cfg,'name':name,'inputs':inputs,'counts':{k:len(data.get(k,[])) for k in counts},'workflows':scopes,
               'forms':[{k:f[k] for k in ('id','doc_type_id','report','template','valid_from','valid_to','basis') if f.get(k)} for f in forms.values()],
               'documents':[{'id':r['id'],'code':r['code'],'name':r['name'],
                             'new_record_money':'integer-minor-units' if r.get('exact_money')==1 else 'legacy-floating-point'} for r in docs.values()]}
        # A declaration does not prove a backend persisted it. Link precisely the
        # test artifact for the named direction: both directions were tested
        # locally, but the live private-provider run compared outgoing books only.
        entry['service_record_evidence']={}
        if c in reviewed:
            for code in ('purchase','sale'):
                entry['service_record_evidence'][code]={
                    'native_local_regression':evidence_ref('tests/country_provider_reference.py'),
                    'expected_mode':'integer-minor-units',
                    'cloud_round_trip':('2026-12-25: synthetic outgoing v2 revision; 35 typed tables and explicit offline reopen'
                                        if code=='sale' else 'not separately exercised for incoming invoices in the live provider run'),
                    'report':'docs/exact-service-records.md'}
        elif c=='de':
            entry['service_record_evidence']['consultancy_purchase']={
                'native_local_regression':evidence_ref('tests/exact_tax_reconciliation_test.py'),
                'expected_mode':'integer-minor-units',
                'cloud_round_trip':'not independently exercised for this purchase type',
                'report':'docs/de-consultancy-purchase.md'}
        # Fingerprint *all* authored data (including payroll/closing/analytics), not
        # only counts. Source path digests detect changed rules/forms even when
        # rate numbers and classification IDs stay unchanged. These are review
        # signals, not authorization to adopt law or proof a test ran in CI.
        entry['record_fingerprints']={tab:{str(r['id']):fingerprint(r) for r in rows} for tab,rows in data.items()}
        paths={f'share/configurations/{cfg}/rules.lua':p/'rules.lua','share/stdplugs/30-invoices.lua':APP/'share/stdplugs/30-invoices.lua'}
        paths.update({f'share/configurations/{cfg}/print/'+f['template']:p/'print'/f['template'] for f in forms.values()})
        for w in scopes:
            paths.update({t.split(':')[0]:APP/t.split(':')[0] for t in w['tests']})
            if w['id']=='aging' and w['status']=='tested':
                ref='share/stdplugs/automation/aging.lua';paths[ref]=APP/ref
            if w['id']=='tax_report' and w['status']=='tested' and c!='ru':
                ref='share/stdplugs/automation/tax_reconciliation.lua';paths[ref]=APP/ref
        entry['implementation_fingerprints']={key:hashlib.sha256(path.read_bytes()).hexdigest() for key,path in sorted(paths.items())}
        for k in ('vat_rates','regulations','workflow_reviews','vat_class_windows','supply_evidence_reviews'):
            entry[k]=sorted(data.get(k,[]),key=lambda r:r['id'])
        result['countries'][c]=entry
    return result

def render(data):
    out=['# Ledger country workflow matrix','',
        'Generated from the six active country configurations and named regressions. **No country is certified for commercial release here.** Russia is an internal reference, not a distribution target. Counting definitions or passing a synthetic test does not grant legal coverage.',
        '','| Profile | Accounts | Documents | Forms | Closing rules | Balance rules | Payroll rules |','|---|---:|---:|---:|---:|---:|---:|']
    for e in data['countries'].values():out+=['| '+e['profile']+' | '+' | '.join(str(v) for v in e['counts'].values())+' |']
    out+=['','## Authored input policy','',
          'The generated policy separates accounting data import from read-only bank statement preview. An enabled input is not a production or filing authorization; 1C remains restricted to its existing internal QA route. The bank preview opens only a user-selected file in a private DE book, never posts or retains it.',
          '', '| Profile | EnterpriseData XML | 1CD | 1CD staging | UNF OData | camt.053 V08 preview |','|---|---|---|---|---|---|']
    for e in data['countries'].values():out+=['| '+e['profile']+' | '+' | '.join('yes' if v else 'no' for v in e['inputs'].values())+' |']
    out+=['','## How to read the matrix','']+[f'- **{s}:** {d}' for s,d in KINDS.items()]
    out+=['','### How new service documents store money','',
          'Posting or printing the right total does not prove that the document, journal and saved revisions store integer minor units. These columns read the actual document-type declarations, not the value displayed on the invoice. An integer declaration alone is not a storage test. Existing books are not converted by changing a declaration.','',
          '| Profile | Service purchase: new record | Service sale: new record | Separate storage evidence |','|---|---|---|---|']
    for e in data['countries'].values():
        codes=next(w['documents'] for w in e['workflows'] if w['id']=='service')
        assert len(codes)>=2
        by_code={r['code']:r['new_record_money'] for r in e['documents']}
        statuses={'integer-minor-units':'integer minor units declared','legacy-floating-point':'**legacy floating-point; no stored-integer guarantee**'}
        evidence=e['service_record_evidence']
        if not evidence:
            proof='Not covered by the four-country storage replay.'
        elif all(by_code[k]==row['expected_mode'] for k,row in evidence.items()):
            if e['profile']=='de-2026':
                proof='[Native consultancy, saved exact evidence and reports](de-consultancy-purchase.md); cloud not separately verified.'
            else:
                proof='[Native purchase and sale](../tests/country_provider_reference.py); [live outgoing cloud, 35 tables + offline reopen](exact-service-records.md).'
        else:
            proof='Source no longer matches the mode required by the named native storage regression; reverify.'
        formats=['`'+d+'`: '+statuses[by_code[d]] for d in codes]
        out+=['| '+e['profile']+' | '+'; '.join(formats[:-1])+' | '+formats[-1]+' | '+proof+' |']
    out+=['','Each cell links to its country section. The detailed table separates document definitions, printable forms, named tests and missing work. The machine-readable export also includes source IDs by topic, rate applicability and evidence windows. A regulator’s homepage is only a pointer, not evidence that a specific workflow complies.','',
          '| Workflow | '+' | '.join(c.upper() for c in COUNTRIES)+' |','|'+ '---|'*(len(COUNTRIES)+1)]
    for i,(_,title,_) in enumerate(ROWS):
        out+=['| '+title+' | '+' | '.join(f"[{data['countries'][c]['workflows'][i]['status']}](#{data['countries'][c]['profile']})" for c in COUNTRIES)+' |']
    for c,e in data['countries'].items():
        cfg=e['profile'];out+=['','## '+cfg,'',f"[Country data](../share/configurations/{cfg}/configuration.lua) · [posting rules](../share/configurations/{cfg}/rules.lua) · [forms](../share/configurations/{cfg}/print).",'',
           '| Workflow | Status / exact boundary | Local document codes; form IDs | Regression |','|---|---|---|---|']
        for w in e['workflows']:
            refs=[]
            for t in w['tests']:
                file,_,sym=t.partition(':');label=sym or file.split('/')[-1];refs.append(f'[`{label}`](../{file})')
            mapped=', '.join('`'+d+'`' for d in w['documents'])
            if w['forms']:mapped+=('; ' if mapped else '')+'forms '+', '.join(map(str,w['forms']))
            out+=['| '+w['title']+' | **'+w['status']+'**: '+w['scope']+' | '+(mapped or '—')+' | '+(', '.join(refs) or '—')+' |']
        out+=['','**Tested product date windows (not statutory effective dates):**']
        for w in e['workflow_reviews']:
            ids=[w[k] for k in ('rate_source_id','form_source_id','period_source_id') if w.get(k)]
            out+=['- `'+w['code']+'`: '+w['valid_from']+' to '+w['reviewed_through']+'; reviewed '+w['reviewed_on']+'. '+w['scope']+' (source IDs '+', '.join(str(i) for i in ids)+').']
        if not e['workflow_reviews']:out+=['- No dated workflow-review records; do not infer 2027 applicability from 2026 setup.']
        out+=['','**Authored source register.** Dates are shown verbatim as claims in the canonical data; a checked date is not a legal effective date.']
        for r in e['regulations']:
            dates=[]
            if r.get('checked_on'):dates.append('checked '+r['checked_on'])
            if r.get('valid_from'):dates.append('authored from '+r['valid_from'])
            if r.get('valid_to'):dates.append('authored to '+r['valid_to'])
            out+=['- '+str(r['id'])+' · ['+r['title']+']('+r['url']+')'+(' · '+', '.join(dates) if dates else '')+'.']
    out+=['','## Reproduce and propose a change','',
        'From the repository root, `python3 -IB apps/ledger/tools/country_workflows.py --json` emits source URLs/IDs, authored effective limits, review windows, raw VAT/applicability rows, per-record fingerprints for all authored tables, and file fingerprints for mapped rules/forms/tests. This reads only repository data. `--compare previous.json` produces a deterministic review diff; it does not fetch remote law, apply changes, file a return or schedule a bot. A changed hash calls for review, not automatic promotion.',
        '', 'Before promoting a country change: identify an official dated text and legal applicability; distinguish proposal/publication/entry into force, including transition rules. Keep old IDs/intervals and historical print behavior; test before/after, rejection controls and affected source postings. Refresh this page only after reviewing the diff. Passing synthetic checks is not an opinion from a local accountant.']
    return '\n'.join(out)+'\n'

def main():
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('--json',action='store_true');a.add_argument('--compare',type=Path,help='prior JSON snapshot; emits a deterministic source/policy diff only');a.add_argument('--check-doc',type=Path)
    opt=a.parse_args();current=snapshot()
    if opt.compare:
        old=json.loads(opt.compare.read_bytes())
        if old.get('format')!=1: raise ValueError('unsupported comparison snapshot')
        sys.stdout.write(changes(old,current))
    elif opt.check_doc:
        if opt.check_doc.read_text()!=render(current):raise SystemExit('country workflow matrix is stale; regenerate and review the diff')
    elif opt.json: print(json.dumps(current,indent=2,ensure_ascii=False,sort_keys=True))
    else:sys.stdout.write(render(current))
if __name__=='__main__':main()
