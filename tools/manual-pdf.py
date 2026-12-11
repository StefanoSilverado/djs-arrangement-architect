#!/usr/bin/env python3
"""The user manuals as PDF, in English and Italian, from docs/manual.

    python3 -m venv venv && venv/bin/pip install markdown pymupdf
    venv/bin/python tools/manual-pdf.py            # needs Google Chrome; writes the two PDFs beside their sources
"""
import html, pathlib, re, subprocess, tempfile
import fitz, markdown

root = pathlib.Path(__file__).resolve().parent.parent
folder = root / "docs/manual"
chrome = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"

LOGO = """<svg class="logo" viewBox="36 44 152 120" fill="none" stroke="currentColor" stroke-width="13" stroke-linejoin="miter">
<path d="M42 52 L82 90 L116 123 L82 156 L47 123 L82 90"/><path d="M106 89 L143 123 L109 157"/><path d="M181 52 L143 89 L180 123 L144 157"/></svg>"""

WORDS = {
    "user-manual": dict(lang="en", manual="User manual", version="Version", contents="Contents", key="Key",
                        what="From a loop to a whole arrangement: hear it, change it, export it, and rebuild it in your DAW."),
    "manuale-utente": dict(lang="it", manual="Manuale utente", version="Versione", contents="Indice", key="Tasto",
                           what="Da un loop a un arrangiamento intero: ascoltalo, cambialo, esportalo e rifallo nella tua DAW."),
}

CSS = """
@page { size: A4; margin: 21mm 20mm 20mm;
  @bottom-left { content: "Arrangement Architect  |  MANUAL"; font: 7.5pt "Avenir Next"; color: #7b8490; }
  @bottom-right { content: counter(page); font: 500 8.5pt "Avenir Next"; color: #3a4048; } }
@page cover { margin: 0; @bottom-left { content: none; } @bottom-right { content: none; } }
* { box-sizing: border-box; -webkit-print-color-adjust: exact; print-color-adjust: exact; }
:root { --ink: #1f242b; --soft: #5c6570; --line: #d9dee5; --blue: #2468cc; --wash: #f3f6fa; }
body { margin: 0; font: 10pt/1.5 "Avenir Next", "Helvetica Neue", sans-serif; color: var(--ink); }
p { margin: 0 0 2.6mm; orphans: 3; widows: 3; } a { color: var(--blue); text-decoration: none; }
.cover { page: cover; width: 210mm; height: 297mm; background: #141518; color: #e8e8e8; position: relative; overflow: hidden; break-after: page; }
.cover .logo { position: absolute; left: 20mm; top: 24mm; width: 19mm; }
.cover .maker { position: absolute; left: 46mm; top: 28.6mm; font-size: 10.5pt; color: #8a929d; }
.cover h1 { position: absolute; left: 20mm; top: 66mm; margin: 0; font-size: 42pt; line-height: 1; font-weight: 600; letter-spacing: -1pt; color: #fff; border: 0; padding: 0; break-before: auto; }
.cover .sub { position: absolute; left: 20mm; top: 89mm; font-size: 19pt; color: #78adff; }
.cover .what { position: absolute; left: 20mm; top: 107mm; width: 116mm; font-size: 11pt; line-height: 1.5; color: #b4bbc5; }
.cover .shot { position: absolute; left: 20mm; top: 148mm; width: 206mm; border-radius: 2mm; border: .3mm solid #3a4048; }
.cover .version { position: absolute; right: 20mm; top: 28.6mm; font-size: 10.5pt; color: #8a929d; }
.toc { break-after: page; } .toc h2 { break-before: auto; }
.toc ol { list-style: none; margin: 0; padding: 0; columns: 1; }
.toc li { margin: 0; } .toc a { display: flex; align-items: baseline; color: var(--ink); }
.toc .t { flex: none; } .toc .d { flex: 1; border-bottom: .25mm dotted #aab3be; margin: 0 2mm; transform: translateY(-1mm); } .toc .n { flex: none; font-variant-numeric: tabular-nums; }
.toc .one { margin-top: 2.6mm; font-weight: 600; font-size: 10.5pt; } .toc .one .no { display: inline-block; width: 9mm; color: var(--blue); }
.toc .two { font-size: 9.2pt; line-height: 1.45; color: var(--soft); padding-left: 9mm; } .toc .two a { color: var(--soft); }
h2 { break-before: page; break-after: avoid; margin: 0 0 6mm; padding-bottom: 3mm; border-bottom: .5mm solid var(--blue); font-size: 23pt; line-height: 1.15; font-weight: 600; letter-spacing: -.3pt; }
h2 .no { color: var(--blue); margin-right: 4mm; }
h2.flow { break-before: auto; margin-top: 9mm; }
h3 { break-after: avoid; margin: 7mm 0 2.6mm; font-size: 13.5pt; line-height: 1.25; font-weight: 600; } h3 .no { color: var(--blue); margin-right: 2.5mm; }
h4 { break-after: avoid; margin: 5.5mm 0 2mm; font-size: 10.8pt; font-weight: 600; }
h2 + h3 { margin-top: 0; }
ul, ol { margin: 0 0 3mm; padding-left: 6mm; } li { margin-bottom: 1.3mm; break-inside: avoid; } li::marker { color: var(--blue); font-weight: 600; }
strong { font-weight: 600; } .ui { font-size: .9em; letter-spacing: .2pt; }
code { font: 8.8pt Menlo, monospace; }
figure { margin: 1mm 0 5mm; break-inside: avoid; } figure img { display: block; width: 100%; border-radius: 1.6mm; }
figure.small { width: 88mm; } figure.mid { width: 140mm; } 
figure.welcome img { object-view-box: inset(310px 390px 310px 390px); aspect-ratio: 660 / 280; }
figure.less { width: 140mm; } figure.area img { object-view-box: inset(70px 0px 72px 76px); aspect-ratio: 1364 / 758; } figure.side { width: 54mm; } figure.side img { object-view-box: inset(108px 10px 330px 1158px); aspect-ratio: 272 / 462; }
figcaption { margin-top: 1.5mm; font-size: 8.3pt; color: var(--soft); }
figure.drawing { margin: 3mm 0 4mm; } figure.drawing svg { width: 100%; font-family: "Avenir Next"; font-size: 14px; }
.box rect { fill: var(--wash); stroke: #b9c3cf; } .name text { text-anchor: middle; fill: var(--ink); font-weight: 500; }
.wire path { stroke: #7b8490; stroke-width: 1.5; fill: none; } .tip path { fill: #7b8490; }
.tap path { stroke-width: 1.8; } .tap text { text-anchor: middle; font-weight: 600; font-size: 13.5px; } .tap text.small { font-weight: 400; fill: var(--soft); font-size: 13px; }
.tap.a path { stroke: #5c6570; } .tap.a circle, .tap.a text:first-of-type { fill: #5c6570; } .tap.b path { stroke: var(--blue); } .tap.b circle, .tap.b text:first-of-type { fill: var(--blue); }
table { break-inside: avoid; width: 100%; border-collapse: collapse; margin: 1.5mm 0 4.5mm; font-size: 9.3pt; line-height: 1.42; }
thead { display: table-header-group; } tr { break-inside: avoid; } th { text-align: left; font-weight: 600; padding: 1.6mm 2.6mm; background: #1f242b; color: #fff; } td { padding: 1.7mm 2.6mm; border-bottom: .25mm solid var(--line); vertical-align: top; }
td:first-child { width: 31%; } table.keys td:first-child { white-space: nowrap; } table.keys td { padding-top: .75mm; padding-bottom: .75mm; } kbd { display: inline-block; padding: 0 1.8mm; border: .25mm solid #b9c3cf; border-bottom-width: .6mm; border-radius: 1mm; background: var(--wash); font: 500 8.6pt/1.4 "Avenir Next"; }
"""
FLOW = {"9": "flow", "8": "flow", "10": "flow"}      # short chapters that follow on the same page
# the part of the window that matters
FIGURES = {"welcome": "welcome", "listener": "small", "clip": "side", "section": "side", **{k: "area" for k in ("material", "reference", "rebuild", "export")}, "versions": "area less"}


def once(text, old, new):
    assert text.count(old) == 1, (text.count(old), old)
    return text.replace(old, new)


def source(name):
    s = (folder / f"{name}.md").read_text()
    version = re.search(rf"{WORDS[name]['version']} ([\d.]+)", s).group(1)
    s = s[s.index("## 1. "):]
    s = re.sub(r"^\*\*([^*\n]+)\*\*$", r"#### \1", s, flags=re.M)         # a bold line by itself is a small heading
    return s, version


def body(s, words):
    out = markdown.markdown(s, extensions=["tables", "sane_lists"])
    heads = []

    def heading(m):
        level, text = int(m.group(1)), m.group(2)
        n = re.match(r"([\d.]+?)\.? (.*)", re.sub("<[^>]+>", "", text))
        if level == 4 or not n: return m.group(0)
        no, title = n.groups()
        slug = "c" + no
        heads.append((level, no, title, slug))
        cls = f' class="{FLOW[no]}"' if FLOW.get(no) else ""
        return f'<h{level} id="{slug}"{cls}><span class="no">{no}</span>{title}</h{level}>'

    out = re.sub(r"<h([234])>(.*?)</h\1>", heading, out)
    out = re.sub(r'href="#(\d+)-[^"]*"', r'href="#c\1"', out)
    out = re.sub(r'<p><img alt="([^"]*)" src="([^"]*/([a-z-]+)\.png)" */?></p>', lambda m: f'<figure class="{FIGURES.get(m.group(3), "")}"><img src="{m.group(2)}" alt="{m.group(1)}"><figcaption>{m.group(1)}</figcaption></figure>', out)
    out = re.sub(r"<strong>([^<a-z]*[A-Z]{3}[^<a-z]*)</strong>", r'<strong class="ui">\1</strong>', out)

    def keys(m):
        t = m.group(0)
        if f"<th>{words['key']}</th>" not in t: return t
        t = re.sub(r"<tr>\s*<td>(.*?)</td>", lambda k: "<tr><td>" + " ".join(f"<kbd>{w.strip()}</kbd>" for w in re.split(r",", k.group(1))) + "</td>", t)
        return t.replace("<table>", '<table class="keys">')
    out = re.sub(r"<table>.*?</table>", keys, out, flags=re.S)
    return out, heads


def page(content, heads, version, pages, words):
    rows = []
    for level, no, title, slug in heads:
        label = f'<span class="no">{no}</span>{title}' if level == 2 else f"{no}  {title}"
        rows.append(f'<li class="{"one" if level == 2 else "two"}"><a href="#{slug}"><span class="t">{label}</span><span class="d"></span><span class="n">{pages.get(slug, "00")}</span></a></li>')
    return f"""<!doctype html><html lang="{words['lang']}"><head><meta charset="utf-8"><title>Arrangement Architect: {words['manual'].lower()}</title><base href="{folder.as_uri()}/"><style>{CSS.replace("MANUAL", words["manual"])}</style></head><body>
<section class="cover">{LOGO}<div class="maker">DJ Silverado Music</div><div class="version">{words['version']} {version}</div><h1>Arrangement Architect</h1><div class="sub">{words['manual']}</div>
<div class="what">{words['what']}</div><img class="shot" src="img/arrange.png" alt=""></section>
<section class="toc"><h2>{words['contents']}</h2><ol>{"".join(rows)}</ol></section>{content}</body></html>"""


def render(text, where):
    with tempfile.TemporaryDirectory() as d:
        f = pathlib.Path(d) / "manual.html"
        f.write_text(text)
        subprocess.run([chrome, "--headless", "--disable-gpu", "--no-pdf-header-footer", "--generate-pdf-document-outline", "--export-tagged-pdf", f"--user-data-dir={d}/profile", f"--print-to-pdf={where}", f.as_uri()], check=True, stderr=subprocess.DEVNULL, timeout=120)


def find_pages(pdf, heads):
    doc, found, at = fitz.open(pdf), {}, 0
    for level, no, title, slug in heads:
        want = html.unescape(title).replace(" ", "")
        size = 20 if level == 2 else 12
        for i in range(at, len(doc)):
            if i < 1: continue
            lines = ["".join(s["text"] for s in l["spans"]) for b in doc[i].get_text("dict")["blocks"] for l in b.get("lines", []) if max(s["size"] for s in l["spans"]) > size]
            if any(want in x.replace(" ", "") or (no + want) in "".join(lines).replace(" ", "") for x in lines):
                found[slug] = i + 1; at = i; break
        assert slug in found, ("not found in the PDF", no, title)
    return found


for name, words in WORDS.items():
    target = folder / f"{name}.pdf"
    s, version = source(name)
    content, heads = body(s, words)
    pages = {}
    for _ in range(3):                      # the numbers in the contents, until they stay the same
        render(page(content, heads, version, pages, words), target)
        new = find_pages(target, heads)
        if new == pages: break
        pages = new
    doc = fitz.open(target)
    doc.set_metadata({**doc.metadata, "title": f"Arrangement Architect: {words['manual'].lower()}", "author": "DJ Silverado Music", "subject": f"{words['version']} {version}", "creator": "", "producer": ""})
    doc.set_toc([[1 if l == 2 else 2, f"{no} {html.unescape(t)}", pages[slug]] for l, no, t, slug in heads])
    doc.saveIncr()
    print(target, len(doc), "pages")
