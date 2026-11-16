#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds the user manual: docs/manual.md -> HTML (pandoc) -> PDF (headless Chrome).
#   tools/build_manual.sh [out.pdf]        default docs/manual.pdf
# Env: PANDOC, CHROME (paths, if not on PATH), IGN_MC_FW_VERSION (shown on the title page).
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-docs/manual.pdf}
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

html=docs/manual.html
"$pandoc" docs/manual.md --standalone --toc --toc-depth=2 --css manual.css \
  --metadata date="$date" --metadata pagetitle="IGN-MC User Manual" -o "$html"
rm -f "$out"                     # so an old PDF can't pass the check below
log="$(mktemp)"
trap 'rm -f "$log" "$html"' EXIT
"$chrome" --headless=new --no-sandbox --disable-gpu --no-pdf-header-footer \
  --print-to-pdf="$out" "file://$PWD/$html" 2>"$log" || true
[ -s "$out" ] || { cat "$log" >&2; echo "PDF not written" >&2; exit 1; }
rm -f "$html"
echo "Manual: $out"
