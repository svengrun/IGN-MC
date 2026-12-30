#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Sven Gruenitz
# SPDX-License-Identifier: GPL-3.0-or-later
"""Page numbers for the contents list of a manual (used by tools/build_manual.sh).

    manual_toc.py --ids manual.md        prints the text with GitHub's link name at each heading
    manual_toc.py page.html first.pdf    adds the page numbers to page.html

Chrome can't print them itself, so the PDF is made twice: the first one says on which page each
heading is. Room for the numbers is there from the start, so the pages don't move.
Also stops with an error if a link in the text has no target.
"""
import re
import sys


def pages(pdf):
    """{heading id: page number}, from Chrome's named destinations (not compressed in its PDFs)."""
    objs = {int(n): body for n, body in re.findall(rb"(\d+) 0 obj\n(.*?)\nendobj", pdf, re.S)}
    cat = next(b for b in objs.values() if b"/Type /Catalog" in b)
    ref = lambda key: int(re.search(rb"/" + key + rb" (\d+) 0 R", cat).group(1))
    order = []

    def walk(n):
        kids = re.search(rb"/Kids \[(.*?)\]", objs[n], re.S)
        if not kids:
            order.append(n)
            return
        for k in re.findall(rb"(\d+) 0 R", kids.group(1)):
            walk(int(k))

    walk(ref(b"Pages"))
    # Characters outside the plain ones are written as #xx in a PDF name.
    name = lambda b: re.sub(rb"#([0-9A-Fa-f]{2})", lambda m: bytes([int(m[1], 16)]), b).decode("utf-8", "replace")
    return {name(k): order.index(int(p)) + 1
            for k, p in re.findall(rb"/([^\s/\[]+)\s*\[(\d+) 0 R", objs[ref(b"Dests")])}


def with_ids(text):
    """Every heading with an explicit id as GitHub makes it: "3.4 Wiring" -> {#34-wiring}."""
    out, seen, code = [], {}, False
    for line in text.split("\n"):
        if re.match(r"\s*(```|~~~)", line):
            code = not code
        m = None if code else re.match(r"(#{1,6} +)(.*?)\s*$", line)
        if m:
            name = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", m[2]).lower()
            name = re.sub(r"[^\w\- ]", "", name).replace(" ", "-")
            n = seen[name] = seen.get(name, -1) + 1
            line = "%s%s {#%s}" % (m[1], m[2], name + ("-%d" % n if n else ""))
        out.append(line)
    return "\n".join(out)


def main():
    if sys.argv[1] == "--ids":
        with open(sys.argv[2], encoding="utf-8") as f:
            sys.stdout.buffer.write(with_ids(f.read()).encode("utf-8"))
        return
    path, first = sys.argv[1:3]
    with open(path, encoding="utf-8") as f:
        html = f.read()
    ids = set(re.findall(r'\bid="([^"]+)"', html))
    bad = sorted(set(re.findall(r'href="#([^"]+)"', html)) - ids)
    if bad:
        sys.exit("links without a target: " + ", ".join(bad))
    with open(first, "rb") as f:
        at = pages(f.read())
    head, toc, rest = re.split(r'(<nav id="TOC".*?</nav>)', html, maxsplit=1, flags=re.S)
    entry = re.compile(r'(<a href="#([^"]+)"[^>]*>)(.*?)</a>', re.S)
    missing = [m[2] for m in entry.finditer(toc) if m[2] not in at]
    if missing:
        sys.exit("no page found for: " + ", ".join(missing))
    toc = entry.sub(lambda m: '%s<span>%s</span><span class="toc-page">%d</span></a>' % (m[1], m[3], at[m[2]]), toc)
    with open(path, "w", encoding="utf-8") as f:
        f.write(head + toc + rest)


if __name__ == "__main__":
    main()
