#!/bin/sh
# Render the real app's views into CGL textures. Never run the desktop binary.
set -eu
usage() { echo "usage: $0 STORE_LOCALE|--all DEMO_WORKSPACE NEW_OUTPUT_DIRECTORY" >&2; exit 2; }
[ "$#" -eq 3 ] || usage
[ "$(uname -s)" = Darwin ] || { echo "Offscreen rendering requires macOS CGL" >&2; exit 1; }
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
root=$(CDPATH= cd -- "$here/../../.." && pwd -P)
store="$root/apps/gitclient/store/version"
case "$1" in
  --all) set_locales=$(for f in "$store"/*.strings; do basename "$f" .strings; done) ;;
  *[!A-Za-z0-9-]*|'') usage ;;
  *) [ -f "$store/$1.strings" ] || usage; set_locales=$1 ;;
esac
[ -f "$2" ] || usage
sample=$(CDPATH= cd -- "$(dirname -- "$2")" && pwd -P)
workspace="$sample/$(basename -- "$2")"
out=$3
[ ! -e "$out" ] && [ ! -L "$out" ] || { echo "Output already exists: $out" >&2; exit 1; }
make -C "$root" -j3 -f Makefile -f packaging/macos/gitclient-media/render.mk build/bin/gitclient-render
mkdir -p "$(dirname -- "$out")"
parent=$(CDPATH= cd -- "$(dirname -- "$out")" && pwd -P)
out="$parent/$(basename -- "$out")"
tmp=$(mktemp -d "$parent/.gitclient-render.XXXXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
trap 'exit 1' HUP INT TERM
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_OBJECT_DIRECTORY GIT_ALTERNATE_OBJECT_DIRECTORIES
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1 GIT_TERMINAL_PROMPT=0
export GIT_OPTIONAL_LOCKS=0 GIT_ALLOW_PROTOCOL=file GIT_NO_LAZY_FETCH=1
export HOME="$tmp/home" XDG_CONFIG_HOME="$tmp/home/.config"
mkdir "$HOME" "$tmp/media"
cd "$sample"
for locale in $set_locales; do
  case "$locale" in
    en-US|de-DE|es-ES|fr-FR) lang=${locale%-*} ;;
    *) lang=$locale ;;
  esac
  mkdir "$tmp/media/$locale"
  "$root/build/bin/gitclient-render" "$lang" "$workspace" "$tmp/media/$locale"
  if command -v asc >/dev/null 2>&1; then
    DO_NOT_TRACK=1 asc screenshots validate --device-type APP_DESKTOP --path "$tmp/media/$locale"
  fi
done
cd "$parent"
mv "$tmp/media" "$out"
echo "Offscreen screenshots saved in $out"
