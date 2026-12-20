#!/usr/bin/env bash
# Test overlay only. Use with a WinRE-only numproc=1 BCD and compatible firmware.
set -euo pipefail
if [[ $# != 4 && ( $# != 5 || ${5:-} != --storage-only ) ]]; then
  echo "Usage: $0 Winre.wim viostor-dir vioinput-dir output.wim [--storage-only]" >&2
  exit 2
fi
[[ -f "$1" && ! -e "$4" && ! -L "$4" ]] || exit 1
tmp=$(mktemp -d "$(dirname "$4")/.xnj-re.XXXXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
mkdir "$tmp"/{storage,input}
cp "$2"/viostor.{cat,inf,sys} "$tmp/storage"
cp "$3"/vioinput.{cat,inf,sys} "$3"/viohidkmdf.sys "$tmp/input"
wimlib-imagex extract "$1" 1 Windows/System32/winpeshl.ini --to-stdout > "$tmp/orig"
printf '%s\n' '[LaunchApp]' 'AppPath=X:\sources\recovery\recenv.exe' > "$tmp/expected"
tr -d '\r' < "$tmp/orig" | diff - "$tmp/expected"
# Refuse to mix unrelated hives, WIM builds or storage drivers.
check() { [[ $(sha256sum < "$1" | cut -d" " -f1) == "$2" ]]; }
wimlib-imagex extract "$1" 1 Windows/System32/config/SYSTEM --to-stdout > "$tmp/base"
check "$tmp/base" 3bbe589220e0bc5b44081acd14bd3255ee0e7d015f5ed4af50b47ddf4fae4ce3
check "$tmp/storage/viostor.inf" 7a8b6346d2afd6c2866c915de15239eca24d229ab536ec6926d5789dac461234
check "$tmp/input/vioinput.inf" 217795fd9d9f9e9b57b95a5bd79b7c1b830cd6ef29c3a762aaf97485e5df45bb
check "$tmp/input/vioinput.sys" 6f3d28cf569f18c8ce1136066c88cfc573be0e7397cd15114be8678510666e16
check "$tmp/input/viohidkmdf.sys" f2f7e290113d4878766086dbe3e5706609dfbde99053ff6e1b26aff2474e6bb5
check "$tmp/storage/viostor.sys" 917bebb136a2941ec50a5bd47764509b0b60a23c0696b922380e4043fd330790
helper=$(realpath "$(dirname "$0")/winre-storage.py")
(
  cd "$tmp"
  cp base SYSTEM
  /usr/bin/python3 "$helper"
  check SYSTEM.bind c99f184cfe9fe37694f7c7217975e86a151790aed9df6d7c8685286d0a648b06
  mv SYSTEM.bind SYSTEM
)
cp --reflink=auto "$1" "$tmp/new.wim"
chmod u+w "$tmp/new.wim"
(
  cd "$tmp"
  if [[ ${5:-} == --storage-only ]]; then
    cp orig winpeshl.ini
  else
    printf '%s\r\n' '[LaunchApps]' 'X:\Windows\System32\drvload.exe, X:\xnj\input\vioinput.inf' 'X:\sources\recovery\recenv.exe' > winpeshl.ini
  fi
  wimlib-imagex update new.wim 1 <<'WIM'
add storage /xnj/storage
add input /xnj/input
add SYSTEM /Windows/System32/config/SYSTEM
add storage/viostor.sys /Windows/System32/drivers/viostor.sys
add storage/viostor.inf /Windows/INF/viostor.inf
add winpeshl.ini /Windows/System32/winpeshl.ini
WIM
  wimlib-imagex extract new.wim 1 Windows/System32/winpeshl.ini --to-stdout | cmp winpeshl.ini -
)
ln "$tmp/new.wim" "$4"
