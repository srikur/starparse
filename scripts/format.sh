#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

CLANG_FORMAT="${CLANG_FORMAT:-clang-format}"
command -v "$CLANG_FORMAT" >/dev/null 2>&1 || { echo "clang-format not found (set CLANG_FORMAT)" >&2; exit 1; }

files=()
while IFS= read -r -d '' f; do files+=("$f"); done \
  < <(find include tests -type f \( -name '*.hpp' -o -name '*.cpp' \) -print0)
[[ ${#files[@]} -gt 0 ]] || exit 0

"$CLANG_FORMAT" -i --style=file "${files[@]}"
perl -pi -e 's/\[\[= /[[=/g; s/, = (?=[A-Z])/, =/g' "${files[@]}"
