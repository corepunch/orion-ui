# New Zealand offshore record storage: IRD application pack

**Status:** draft for the operator; no IRD approval or filing evidence is present in the repository. Keep NZ cloud books disabled until written authorization covering the actual arrangement is received and recorded.

## Proposed arrangement to disclose

- Product: Orion Ledger, online-only desktop accounting client; customer records may include books of account, invoices/taxable supply information, supply correction information, counterparties and related accounting records.
- Provider and location: Appwrite Cloud, existing R1 project/database in Frankfurt, Germany (`fra.cloud.appwrite.io`); deployed native Functions `ledger-v5` (password accounts) and `ledger-demo` (German synthetic guest demo). R1 is a synthetic test service, not production. Do not describe Frankfurt as NZ-local storage.
- Scope requested: authorization for the registered person to keep and retain in that named offshore cloud arrangement copies of records issued by them and sufficient records needed to ascertain GST liability, for the statutory retention period, subject to the controls and evidence supplied in the application. Seek separate written advice/authorization if the Commissioner considers the provider rather than each registered person must apply.
- Existing release gate: NZ cloud books remain blocked; the project records no written IRD authorization. Existing NZ workflow qualification is narrow and does not establish approval for offshore record storage.

## Operator checklist

1. Confirm the applicant is the NZ registered person (legal name, NZBN, IRD number, GST registration and contact) and identify the records, business activities, dates and taxable periods covered. Obtain written authorization before enabling this storage route.
2. Attach the provider contract and data-processing terms; exact project/database and region evidence; data-flow and subprocessor/backup locations; access-control, encryption, audit, export and incident-response descriptions; availability and continuity plan; and a sample English-language export readable by IRD.
3. Describe how the person can promptly retrieve and provide records to the Commissioner, retain them for at least 7 years after the end of the relevant taxable period, and handle provider outage, termination, migration, deletion requests and lawful retention. Identify who holds the authoritative records and how records remain accessible throughout the period.
4. Apply in writing to the Commissioner of Inland Revenue requesting authorization under GST Act 1985 s 75(3) to keep and retain the specified records outside New Zealand. Ask IRD to state the approved records, person, provider/location, conditions and effective date in its written notification. Keep the application and decision in the release evidence; do not infer approval from submitting it or from an IRD account/service.
5. After written decision, have NZ tax counsel/accountant compare every condition with the deployed arrangement, update customer disclosures and retention/deletion policy, then record the approval reference, date, scope, conditions and verification evidence. Enable NZ cloud storage only for the approved scope.

## Official sources

- [GST Act 1985, s 75 (keeping of records)](https://www.legislation.govt.nz/act/public/1985/141/en/2026-03-31/sections/DLM85281/): records include books of account and GST evidence; the section sets the seven-year rule and permits the Commissioner, on written application, to authorize specified records to be kept/retained outside NZ by written notification.
- [IRD Record keeping](https://www.ird.govt.nz/records): electronic records are covered; keep records for at least 7 tax years; for offshore/cloud storage, either the taxpayer or cloud provider needs IRD approval.
- [IRD Records of income and expenses](https://www.ird.govt.nz/managing-my-tax/record-keeping/records-of-income-and-expenses): bookkeeping software is permitted, with required business records retained for seven years.
- [IRD Taxable supply information](https://www.ird.govt.nz/gst/tax-invoices-for-gst/how-tax-invoices-for-gst-work): taxable supply information is the current GST evidence terminology; it must be provided to registered buyers within 28 days of request for supplies over NZ$200 (or an agreed alternative date). This is separate from offshore-storage authorization.
- [Appwrite Cloud endpoint](https://fra.cloud.appwrite.io/v1): deployed R1 endpoint identifies Frankfurt (`fra`); this endpoint alone does not establish all backup/subprocessor locations, which the operator must obtain from Appwrite contract/service evidence.
