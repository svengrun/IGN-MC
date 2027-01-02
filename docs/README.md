# Editing the documentation

| File | |
|---|---|
| `manual.md` | User manual |
| `assembly.md` | Assembly and installation guide |
| `manual.css` | Style of both PDFs |
| `img/` | Drawings (`*.svg`) and pictures |

- **Text:** plain Markdown, shown formatted on GitHub. Links to a section use GitHub's names, for example
  `[3.4](#34-wiring)`; change them when you change a heading. The PDF build fails on a link without a target.
- **Warnings:** `> **WARNING:**` (engine, aircraft, people) or `> **CAUTION:**` (the unit), before the step
  they belong to.
- **Steps:** one action each, 20 words at most; other sentences 25.
- **Tables:** the dashes under the header set the column widths in the PDF. Put a table that is longer than a page
  in `<div class="longtable">`.
- **Drawings:** edit `img/*.svg`, except `asm_*.svg`: `tools/asm_drawings.py` makes those.
- **Screenshots:** `tools/screenshot.py`, see [`tools/screenshot.md`](../tools/screenshot.md). Blur the access point
  password and the QR code on the Wi-Fi page before committing.
- **PDF:** `tools/build_manual.sh` makes `manual.pdf`. GitHub Actions builds it on every change and attaches it to
  each firmware release.
