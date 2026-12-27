#!/usr/bin/env bash
# Source-only clean rebuild; input dependencies verified/extracted in prior qualification.
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd)
D=$(realpath "${LEDGER_WASM_DEP_ROOT:-$H/..}")
REPO=$(realpath "${1:?exact base repo}")
PLATFORM=$(realpath "${2:?exact pinned platform headers dir}")
ROOT=$(realpath -m "${3:?new disposable dir}")
BASE=964f7b1fa423da86db17663b4ed1be62b8827689
test ! -e "$ROOT"
printf '%s  %s
' b242f2077bf086cc3b01f0128d4c9a9899fd194215c021ab22a89eb982db75c6 "$PLATFORM/events.h" 7d035966175cdc7c4a0ef66daadfccd8e8a1fd96678e49967341150a78a19167 "$PLATFORM/platform.h" 2df70145297e90f650f54aa631f7b447d5e885beb0a6cb95bd426be8ceb43012 "$D/out/liblua54-wasm.a" 091cb873e4c93b43feb2b4fd9421bb09b5f7a5a7cf12434785fabb78d72e8f9d "$D/deps/libxml2-2.15.4/.libs/libxml2.a" | sha256sum --check --status
mkdir -p "$ROOT/src" "$ROOT/out"
git -C "$REPO" archive "$BASE" apps/ledger orion share/lua tools docs/business-platform-api.json Makefile | tar -xf - -C "$ROOT/src"
cd "$ROOT/src"
mkdir -p platform
cp "$PLATFORM/platform.h" "$PLATFORM/events.h" platform/
patch -p1 < "$H/ledger-headless-candidate.patch"
cp "$H"/headless_resources.{c,h} .
python3 "$H/generate_resources.py" "$ROOT/src"
SDK="$D/toolchain/root/opt/wasi-sdk"
LUA="$D/deps/lua-5.4.9/src"
XML="$D/deps/libxml2-2.15.4"
G=build/generated
mkdir -p "$G/apps/ledger" "$G/orion/script" "$G/lua"
cc -O2 -DLEDGER_WASM_HEADLESS -D_DEFAULT_SOURCE -I. -I"$SDK/include/libxml2" tools/orionc.c -L"$SDK/lib" -Wl,-rpath,"$SDK/lib" -lxml2 -o "$ROOT/out/orionc"
cc -O2 -DLEDGER_WASM_HEADLESS -D_DEFAULT_SOURCE -I. -I"$SDK/include/libxml2" tools/cgen.c -L"$SDK/lib" -Wl,-rpath,"$SDK/lib" -lxml2 -o "$ROOT/out/cgen"
"$ROOT/out/orionc" --input apps/ledger/ledger.orion --output "$G/apps/ledger/ledger.h" --prefix ledger
for input in orion/script/*.cgen apps/ledger/executor.cgen; do
 "$ROOT/out/cgen" --input "$input" --output "$G/${input%.cgen}_lua.h"
done
python3 tools/script_metadata.py --registry "$G/orion/script/modules.h" --annotations "$G/lua" orion/script/*.cgen
python3 tools/generate_lua_api.py apps/ledger/ledger-api.xml --header "$G/apps/ledger/ledger_api.h"
python3 tools/generate_executor_contract.py apps/ledger/executors.xml --header "$G/apps/ledger/executor_contract.h" --lua "$G/apps/ledger/executor.lua" --docs "$G/apps/ledger/executor.md"
python3 tools/embed_text.py apps/ledger/config_data.lua ledger_config_data_parser > "$G/apps/ledger/config_data.h"
python3 -IB apps/ledger/tools/builtin_profiles.py header "$G/apps/ledger/business_bundle.h"
python3 -IB tools/company_jurisdictions.py c "$G/apps/ledger/service_jurisdictions.h"
ccflags=(-O2 -DLEDGER_WASM_HEADLESS -DLEDGER_FULL_HEADLESS -D_DEFAULT_SOURCE -ffunction-sections -fdata-sections -mllvm -wasm-enable-sjlj -mllvm -wasm-use-legacy-eh=false -I. -Iapps/ledger -I"$G" -I"$LUA" -I"$XML/include")
files=("$H/worker_probe.c" orion/user/{database,db_schema_xml,display_group,i18n,money,spellout,inflect}.c orion/script/{script_host,script_template}.c headless_resources.c "$H/wasi_deny.c")
"$SDK/bin/clang" "${ccflags[@]}" "${files[@]}" "$D/out/liblua54-wasm.a" "$XML/.libs/libxml2.a" -mexec-model=reactor -lsetjmp -lm -Wl,--gc-sections -Wl,--max-memory=67108864 -Wl,--wrap=time -Wl,--wrap=clock -Wl,--export=input_ptr -Wl,--export=output_ptr -Wl,--export=error_ptr -Wl,--export=intent_run -o "$ROOT/out/worker-probe.wasm"
sha256sum "$ROOT/out/worker-probe.wasm"
