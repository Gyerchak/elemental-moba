#!/usr/bin/env python3
"""Build the PDF versions of the project documentation (docs/pl, docs/en, docs/README.md).

    python3 tools/make_docs_pdf.py            → docs/pdf/README.pdf, docs/pdf/pl/DOKUMENTACJA.pdf, docs/pdf/en/DOCUMENTATION.pdf

Needs: markdown-it-py, weasyprint (both installed system-wide on the dev PC).
One PDF per language: the main document + all maker documents (pl/kreatory, en/creators) as chapters 14–20.
Links between these .md files become links inside / between the PDFs; links to other .md files point at the
original .md file; images are embedded.
"""
import os
import re
import sys
from pathlib import Path

from markdown_it import MarkdownIt
import subprocess
import tempfile
from weasyprint import CSS, HTML

ROOT = Path(__file__).resolve().parent.parent
DOCS = ROOT / "docs"
OUT = DOCS / "pdf"
MD = MarkdownIt("commonmark", {"html": True}).enable(["table", "strikethrough"])
# Screenshots are big PNGs → the PDFs embed JPEG copies (made once, kept in the temp folder).
JPEG_CACHE = Path(os.environ.get("ACODE_BOX_SCRATCH", tempfile.gettempdir())) / "em-docs-jpeg"


def jpeg_copy(img: Path) -> Path:
    if img.suffix.lower() != ".png" or not img.exists():
        return img
    out = JPEG_CACHE / (img.stem + ".jpg")
    if not out.exists() or out.stat().st_mtime < img.stat().st_mtime:
        JPEG_CACHE.mkdir(parents=True, exist_ok=True)
        subprocess.run(["magick", str(img), "-resize", "1400x>", "-quality", "82", str(out)], check=True)
    return out

CSS_TEXT = r"""
@page {
  size: A4; margin: 18mm 15mm 18mm 15mm;
  @bottom-center { content: counter(page) " / " counter(pages); font-size: 8pt; color: #666; }
  @top-right { content: string(doctitle); font-size: 8pt; color: #888; }
}
html { font-family: "Noto Sans", "DejaVu Sans", sans-serif; font-size: 9.5pt; line-height: 1.45; color: #1d1d1f; }
h1 { string-set: doctitle content(); font-size: 22pt; color: #8a2b0e; border-bottom: 3px solid #d0521b;
     padding-bottom: 4pt; margin-top: 0; }
h2 { font-size: 15pt; color: #8a2b0e; border-bottom: 1px solid #e3b9a5; padding-bottom: 2pt;
     margin-top: 18pt; page-break-after: avoid; }
body.main h2:not(:first-of-type) { page-break-before: always; }  /* only the two main documents */
h3 { font-size: 12pt; color: #2b4a7a; margin-top: 12pt; page-break-after: avoid; }
h4, h5 { font-size: 10.5pt; color: #2b4a7a; page-break-after: avoid; }
p, li { orphans: 2; widows: 2; }
a { color: #1f5fa8; text-decoration: none; }
table { border-collapse: collapse; width: 100%; margin: 6pt 0 10pt; font-size: 8.3pt; }
th { background: #f3e4dc; color: #4a1a07; text-align: left; }
th, td { border: 1px solid #cfc4be; padding: 3pt 5pt; vertical-align: top; word-wrap: break-word; }
tr { page-break-inside: avoid; }
tr:nth-child(even) td { background: #faf7f5; }
code { font-family: "DejaVu Sans Mono", monospace; font-size: 8pt; background: #f2f2f4;
       padding: 0 2pt; border-radius: 2pt; }
pre { background: #f4f4f6; border: 1px solid #ddd; border-left: 3px solid #d0521b; padding: 6pt 8pt;
      white-space: pre-wrap; word-wrap: break-word; font-size: 7.8pt; page-break-inside: avoid; }
pre code { background: none; padding: 0; }
blockquote { margin: 8pt 0; padding: 5pt 10pt; background: #fff6e8; border-left: 4px solid #e39b2d; color: #3a2a10; }
blockquote p { margin: 3pt 0; }
img { max-width: 100%; max-height: 120mm; display: block; margin: 6pt auto; border: 1px solid #ccc;
      page-break-inside: avoid; }
hr { border: none; border-top: 1px solid #ddd; margin: 12pt 0; }
"""


# One PDF per language: the main document, then the maker documents in this order (chapters 14, 15, …).
BOOKS = {
    "pl": (DOCS / "pl" / "DOKUMENTACJA.md", DOCS / "pl" / "kreatory",
           ["README.md", "kreator-postaci.md", "kreator-map.md", "kreator-przedmiotow.md",
            "kreator-jednostek.md", "kreator-zestawow.md", "narzedzia-dodatkowe.md"]),
    "en": (DOCS / "en" / "DOCUMENTATION.md", DOCS / "en" / "creators",
           ["README.md", "champion-maker.md", "map-maker.md", "item-maker.md",
            "unit-maker.md", "loadout-maker.md", "extra-tools.md"]),
}
FIRST_PART_NUMBER = 14


def pdf_of(md: Path) -> Path:
    return OUT / md.relative_to(DOCS).with_suffix(".pdf")


def link_map():
    """Every converted .md file → (the PDF it ends up in, the id of its start inside that PDF; "" = the top)."""
    where = {(DOCS / "README.md").resolve(): (pdf_of(DOCS / "README.md"), "")}
    for main, folder, parts in BOOKS.values():
        where[main.resolve()] = (pdf_of(main), "")
        for name in parts:
            where[(folder / name).resolve()] = (pdf_of(main), part_key(folder / name))
    return where


def part_key(md: Path) -> str:
    return "part-" + md.stem.lower()


def fix_links(html: str, src: Path, out_pdf: Path, where: dict, key: str = "") -> str:
    def repl(m):
        attr, href = m.group(1), m.group(2)
        if re.match(r"^[a-z]+:", href):
            return m.group(0)
        if href.startswith("#"):  # a link inside the same .md file
            return f'{attr}="#{key + "--" if key else ""}{href[1:]}"'
        path, _, frag = href.partition("#")
        target = (src.parent / path).resolve()
        if attr == "src":  # images: absolute file URL → embedded
            return f'{attr}="{jpeg_copy(target).as_uri()}"'
        if target in where:
            pdf, tkey = where[target]
            fid = (f"{tkey}--{frag}" if tkey else frag) if frag else tkey
            if pdf == out_pdf:
                return f'{attr}="#{fid or "top"}"'
            return f'{attr}="{os.path.relpath(pdf, out_pdf.parent)}{"#" + fid if fid else ""}"'
        return f'{attr}="{os.path.relpath(target, out_pdf.parent)}{"#" + frag if frag else ""}"'

    return re.sub(r'(href|src)="([^"]+)"', repl, html)


def github_ids(body: str, prefix: str = "") -> str:
    """Give every heading the id GitHub would give it, so "#…" links inside the documents work in the PDFs."""
    seen = {}

    def repl(m):
        text = re.sub(r"<[^>]+>", "", m.group(3))
        text = re.sub(r"&[a-z]+;|&#\d+;", "", text)
        slug = re.sub(r"[^\w\- ]", "", text.strip().lower()).replace(" ", "-")
        n = seen.get(slug, 0)
        seen[slug] = n + 1
        hid = prefix + (slug if n == 0 else f"{slug}-{n}")
        return f'<h{m.group(1)}{m.group(2)} id="{hid}">{m.group(3)}</h{m.group(1)}>'

    return re.sub(r"<h([1-6])([^>]*)>(.*?)</h\1>", repl, body, flags=re.S)


def as_chapter(body: str, number: int) -> str:
    """A maker document inside the big PDF: every heading one level lower, numbered as chapter <number>."""
    def repl(m):
        level, attrs, inner = int(m.group(1)), m.group(2), m.group(3)
        if level == 1:
            inner = f"{number}. {inner}"
        else:
            inner = re.sub(r"^(\d+(?:\.\d+)*)\.?\s", lambda n: f"{number}.{n.group(1)} ", inner)
        new = min(level + 1, 6)
        return f"<h{new}{attrs}>{inner}</h{new}>"

    return re.sub(r"<h([1-6])([^>]*)>(.*?)</h\1>", repl, body, flags=re.S)


def render(md: Path, out_pdf: Path, where: dict, key: str = "", chapter: int = 0) -> str:
    text = md.read_text(encoding="utf-8")
    if chapter:  # the big PDF has one table of contents (and bookmarks) → drop the document's own
        text = re.sub(r"^## (Spis treści|Table of contents)\n.*?(?=^## )", "", text, flags=re.M | re.S)
    body = MD.render(text)  # CommonMark + tables, like GitHub (keeps list numbers such as "0." and "6.")
    body = github_ids(body, key + "--" if key else "")
    if chapter:
        body = f'<div id="{key}"></div>' + as_chapter(body, chapter)
    return fix_links(body, md, out_pdf, where, key)


def write_pdf(body: str, out: Path, lang: str, title: str, main: bool):
    # WeasyPrint ignores <ol start="N"> → set the list counter by hand
    body = re.sub(r'<ol start="(\d+)">', lambda m: f'<ol style="counter-reset: list-item {int(m.group(1)) - 1}">', body)
    # a key/value table written as "| | |" has an empty header row → drop it
    body = re.sub(r"<thead>\s*<tr>(\s*<th>\s*</th>)+\s*</tr>\s*</thead>", "", body)
    html = (f'<!doctype html><html lang="{lang}"><head><meta charset="utf-8"><title>{title}</title></head>'
            f'<body class="{"main" if main else "part"}"><div id="top"></div>{body}</body></html>')
    out.parent.mkdir(parents=True, exist_ok=True)
    HTML(string=html, base_url=str(DOCS)).write_pdf(out, stylesheets=[CSS(string=CSS_TEXT)])
    print(f"{out.relative_to(ROOT)}  ({out.stat().st_size // 1024} KB)")


def title_of(md: Path) -> str:
    m = re.search(r"^# (.+)$", md.read_text(encoding="utf-8"), re.M)
    return m.group(1) if m else md.stem


def main():
    where = link_map()
    only = sys.argv[1:]  # e.g. "pl", "en", "README"
    readme = DOCS / "README.md"
    if not only or "README" in only:
        write_pdf(render(readme, pdf_of(readme), where), pdf_of(readme), "pl", title_of(readme), False)
    for lang, (main_md, folder, parts) in BOOKS.items():
        if only and lang not in only:
            continue
        out = pdf_of(main_md)
        body = render(main_md, out, where)
        for i, name in enumerate(parts):
            md = folder / name
            body += render(md, out, where, part_key(md), FIRST_PART_NUMBER + i)
        write_pdf(body, out, lang, title_of(main_md), True)


if __name__ == "__main__":
    main()
