#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds a manual: docs/<name>.md -> HTML (pandoc) -> PDF (headless Chrome).
#   tools/build_manual.sh [out.pdf] [source.md]   default docs/manual.pdf from docs/manual.md
#   tools/build_manual.sh dist/IGN-MC-assembly.pdf docs/assembly.md
# Env: PANDOC, CHROME (paths, if not on PATH), IGN_MC_FW_VERSION (shown on the title page).
set -euo pipefail
cd "$(dirname "$0")/.."
src=${2:-docs/manual.md}
[ -f "$src" ] || { echo "$src not found" >&2; exit 1; }
out=${1:-${src%.md}.pdf}
mkdir -p "$(dirname "$out")"
out="$(cd "$(dirname "$out")" && pwd)/$(basename "$out")"
pandoc=${PANDOC:-pandoc}

chrome=${CHROME:-}
if [ -z "$chrome" ]; then
  for c in google-chrome google-chrome-stable chromium chromium-browser \
           "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"; do
    if command -v "$c" >/dev/null 2>&1 || [ -x "$c" ]; then chrome=$c; break; fi
  done
fi
[ -n "$chrome" ] || { echo "Chrome or Chromium not found (set CHROME)" >&2; exit 1; }

date="$(date +%Y-%m-%d)"
[ -n "${IGN_MC_FW_VERSION:-}" ] && date="For firmware ${IGN_MC_FW_VERSION}"

# The HTML goes next to the source so the relative paths to img/ and manual.css work.
html="${src%.md}.html"
title="$(sed -n 's/^title: *"\(.*\)"$/\1/p' "$src" | head -1)"
# The headings get their link names from manual_toc.py: pandoc versions differ in that.
python3 tools/manual_toc.py --ids "$src" | "$pandoc" -f markdown-auto_identifiers --standalone --toc --toc-depth=2 --css manual.css \
  --metadata date="$date" --metadata pagetitle="${title:-IGN-MC}" -o "$html"
rm -f "$out"                     # so an old PDF can't pass the check below
log="$(mktemp)"
trap 'rm -f "$log" "$html"' EXIT
print_pdf() {
  rm -f "$out"
  "$chrome" --headless=new --no-sandbox --disable-gpu --no-pdf-header-footer \
    --generate-pdf-document-outline --print-to-pdf="$out" "file://$PWD/$html" 2>"$log" || true
  [ -s "$out" ] || { cat "$log" >&2; echo "PDF not written" >&2; exit 1; }
}
# Twice: the first PDF tells the page numbers for the contents.
print_pdf
python3 tools/manual_toc.py "$html" "$out"
print_pdf
rm -f "$html"
echo "$(basename "$src"): $out"
