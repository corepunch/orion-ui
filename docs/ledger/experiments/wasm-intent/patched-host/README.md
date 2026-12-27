# Fixed synthetic Appwrite WASM witness with patched Wasmtime 51.0.2

**QA only. Never run this against the Ledger owner project or user records.** No shipping code or financial endpoint is enabled. This is a fixed synthetic computation witness, not authenticated issuance, legal accounting certification, actual provider storage atomicity, production isolation, or an approval to use this private runtime for user data. It does not replace the ordinary project’s financial authority/ACL/transaction checks.

## Observed actual test (2026-12-27)

One Free, unclaimed Frankfurt Appwrite Zero project, one disabled-admin-only Function, no execution roles, API key scopes, events, schedule, DB, users, or buckets. Exact reviewed source package SHA-256 `77c4f12bb6e3a1a8d4c1e60ac5172186772c7347a979a58ff97194c3cb9c7cec` (10,127,316 B; 13 regular members); CLI source serialization changed container bytes, but 13/13 downloaded source hashes matched. Download SHA `4327ac65e4e6d7491c1a43cced41037978e473dec96b0f2873f6a638dcbdd378`; build 21 s/26,664,960 B. The credential-free evidence is `actual-hosted-summary.json` (SHA `b1bb3f563b81502d51393d9cb03fb360ce6bc307d9afe6d3b5b8296cdd45d824`).

One completed HTTP 200 synchronous execution: provider duration 12.994 s, measured Function main 8,484.5 ms, peak host RSS 84,852 KiB (~82.9 MiB), fixed benign cap/OOB/fuel/timed epoch/fresh store green (21.1 ms timed interruption; no guest imports). Actual Python 3.12 Alpine x86_64. The worker module `27acbf624d971e59fdc0c42f8f233ad9ea9c55d7cf59e48ed0b4d4bb928cf5c3` is byte-identical to independently rebuilt experiment #483 (1,422,669 B, zero imports). JIT 4,929.5 ms, 8 guest calls total including 5 negative controls, 25/25 refusals. Three sequential fixed native oracle outputs:

| Fixed synthetic operation | Compute ms | Fuel | Linear bytes | Output bytes | Independent native byte SHA-256 |
|---|---:|---:|---:|---:|---|
| Post | 22.1 | 81,557,810 | 1,310,720 | 7,740 | `0a28a0713ac6f6b9b7238eac190339131677d2a8abc098ae079b3ad86f053939` |
| Produce issued original | 76.3 | 90,643,614 | 1,376,256 | 11,499 | `d12845c6191d1e353e8fa510dd3fc4065c0fe5eb079359c8a39eb0cdd7c5bd19` |
| Full unpaid NZ correction | 31.5 | 95,897,884 | 1,507,328 | 17,904 | `1c2dd12fe70cc51aef25d12404b34ccb500fc6787fa5d1b850132422f72dc4e2` |

Provider duration includes platform overhead, not solely JIT. Linear guest memory and process RSS are separate metrics; only the one observed sample, not a population percentile, sustained capacity or production SLA. Exact teardown: zero delete exit 0; three public account/project/Function reads 404 `project_not_found`; isolated project list empty, status exit 1, private session absent. No account data, no owner project touched, no paid resources, one execution, no reattempt.

## Upstream and private binding provenance

Official maintained Python binding on [PyPI](https://pypi.org/project/wasmtime/) was 51.0.0 at qualification; later core fixes exist ([51.0.2](https://github.com/bytecodealliance/wasmtime/releases/tag/v51.0.2), [52.0.1](https://github.com/bytecodealliance/wasmtime/releases/tag/v52.0.1), [advisories](https://github.com/bytecodealliance/wasmtime/security/advisories)). The earlier benign 51.0.0 hosting witness was not safe evidence for financial input. This distinct test uses explicit private distribution `ledger-qa-wasmtime==51.0.2+corepunch.qa1`, not an official upstream Python release.

Binding source pinned to signed commit `8202959f035a131d208b81ef1809e7c6347eee3c` / Git tree `3a994d6b5955ee7d9f5d9497f3aedc39d009c906` (all 92 blobs verified); core 51.0.2 signed commit `64d947f7a7e9d4f7e57514242653738f63d19dce` immutable official release. Private source build uses official PEP517 backend and C-binding generator with three narrowly scoped changes: pinned local official core, regenerated bindings, separate private distribution/name/version and explicit provenance JSON. The official asset SHA is verified against the immutable release API digest; no independent release artifact attestation was verified. 48 C headers unchanged except two version macros in `wasmtime.h`; 783 exported symbols both versions, only two versioned internal helper names change; all 771 physical Python `dll.*` references present. Regenerated `_bindings.py` SHA `618b9af493b4ac1ff04b6453abb5695136fcc80eed56482007ad123ed7aa64b6` byte-identical to source. Four clean musl builds byte-identical wheel 9,650,341 B SHA `f1760ffb5f2837ec52e8696d16e6edfa33ca4900442eae834c56a797087eca2c`, exact core library SHA `f0929962d8c0e5b5be221f59c3326dd30d9dabb0449efb7f183fc4a89530a986`. Two glibc builds byte-identical 9,611,186 B SHA `e137d0594c7d950c9c4eb4d340246e1c81b8d7058d5f7e26e12ba3798d56d278`, core library SHA `96045a782800c9ac6e3cfcd1fc7892961e16adde90919922d99c7a6a2c0f6520`, local actual fixed host 1.697 s/76,264 KiB and all three hashes + 25 refusals. Six wheel RECORDs and embedded full upstream libraries exact. Same-host reproduction, not fully hermetic/independent host toolchain build.

## Recreate from source only (offline build; no provider setup)

Do **not** copy a wheel/WASM/tar into Git. Use a fresh private scratch directory `WORK`, never the owner checkout. Supply exact #483 source directory `BASE` (current source-only experiment under `docs/ledger/experiments/wasm-intent/`; pin all file hashes checked by preparer), and rebuild the module using that experiment’s instructions. Use public IANA 2026c `Pacific/Auckland` TZif (SHA `8000e3a323e8fd0212414e9426b020707a771c368ca0e151747f9ddb7b814b27`), fixed only for synthetic January 2027 dates. No user/account XML or external inputs. Download reviewed public inputs into `$WORK/inputs`:

* `binding.tar.gz`: https://codeload.github.com/bytecodealliance/wasmtime-py/tar.gz/8202959f035a131d208b81ef1809e7c6347eee3c SHA `2f6f79cf5dcbeae7344e702f8524fd2df7c9eef70a2992519ece309f56437169`; verify Git blob/tree identity and signed commit separately.
* `core51.0.2-musl.tar.xz`: https://github.com/bytecodealliance/wasmtime/releases/download/v51.0.2/wasmtime-v51.0.2-x86_64-musl-c-api.tar.xz SHA `1d2414bf12c5fee444c7e65a2d700a9deb7ad85e8d873c2d7ca2beffdbce33e8`.
* `core51.0.2-glibc.tar.xz`: https://github.com/bytecodealliance/wasmtime/releases/download/v51.0.2/wasmtime-v51.0.2-x86_64-linux-c-api.tar.xz SHA `f3ba9833ebf8de262d21e1fa0c3ad584911d4525719d17c4ad912edf3efdfd72`.
* Exact `binding-tree-receipt.json` and `build-wheel-receipt.json` from this folder, four dependency wheels at the listed official URLs and SHA-256. No pip system install; exact Python 3.12.16 and GCC 14.2.0 Debian14.2.0-19 executable pins checked. Build scripts require normal Python (no `-O`); no network during build. `SOURCE_DATE_EPOCH=1797530400`, `PYTHONHASHSEED=0`, `TZ=UTC`.

```sh
python3 build-private.py "$WORK" musl clean-c
python3 build-private.py "$WORK" musl clean-d
python3 build-private.py "$WORK" glibc clean-h
python3 verify-receipt.py "$WORK"
# Review new reproducibility-receipt.json, then pass its explicit approved SHA:
python3 prepare-fixed-host.py "$WORK" "$BASE" "$MODULE" "$TZIF" musl "$REVIEWED_RECEIPT_SHA"
```

The relocated source-only recipe was exercised in another fresh private directory; both musl builds and glibc build reproduced the same exact wheel hashes, and the local generated glibc entrypoint again returned all three oracle hashes and 25 refusals (1,530.5 ms/75,844 KiB). The newly generated receipt/package is a separate local candidate, not the historical hosted artifact.

The historical host-generated provenance receipt SHA was `c88c2d37da89abf93d80d6e699b9e104ccc9413c0e21aeeef904a9015ec74dd9`. The source-only relocation strips host-specific private executable paths and records the local toolchain; a new receipt/package hash is expected and must be independently reviewed rather than represented as the historical package. Exact binary wheel hash and module/oracle pins may not be repinned to make a failure pass. This recipe does not authorize any future hosted test.

## Hosted replay requirements (only separately authorized)

On one newly created independently disposable no-charge unclaimed Zero project, verify empty Appwrite DB/users/buckets/functions and free 0.5CPU/512 MiB runtime, included 2CPU/2GiB build. One disabled Function, `execute=[]`, `scopes=[]`, `events=[]`, no schedule or interval; Python3.12, `main.py`, timeout30, logging disabled, offline build command `python3 -m pip install --no-index --no-deps --require-hashes -r requirements.txt`. No API key in Function source, SDK/REST/network/DB use or caller payload reading. Upload only independently reviewed clean 13-member source archive; verify downloaded member hashes and active disabled Function before a single admin-only execution with empty fixed body. Failure means stop and clean up, no bypass, no alternative runtime/owner project or retry. Verify one completed output against pinned 3 native bytes and 25 refusals; immediately delete exact test project and verify public 404/list empty/status absent/session removed. Never claim authentication, persistence, legal issuance, or shipping support from this demonstration.

**Remaining production gates:** upstream-maintained patched binding or independently managed supported reproducible release process with advisory response; full installed package and embedded library hash validation *before* import/native loader execution (current synthetic test verifies approved wheel bytes and installed library after import); no-user-input/credential scope maintained; actual authenticated owner-generation/authorization/retention and native transaction publication independently reviewed; capacity, adversarial isolation, deadlines, exact financial workflow qualification per country. No public activation or data migration.
