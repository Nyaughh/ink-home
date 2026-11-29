"""Build the small EPUB and TXT that the Ink OS tests and screenshots read.

    python os/tools/make_fixture.py

The prose is public domain (Melville, Austen) plus generated filler, so the
fixtures can ship with the source.
"""
import zipfile
from pathlib import Path

OUT = Path(__file__).resolve().parents[1] / "tests/fixtures"

MOBY = [
    "Call me Ishmael. Some years ago—never mind how long precisely—having little or no money in my "
    "purse, and nothing particular to interest me on shore, I thought I would sail about a little and see "
    "the watery part of the world. It is a way I have of driving off the spleen and regulating the "
    "circulation.",
    "Whenever I find myself growing grim about the mouth; whenever it is a damp, drizzly November in my "
    "soul; whenever I find myself involuntarily pausing before coffin warehouses, and bringing up the rear "
    "of every funeral I meet; then, I account it high time to get to sea as soon as I can.",
    "There is nothing surprising in this. If they but knew it, almost all men in their degree, some time "
    "or other, cherish very nearly the same feelings towards the ocean with me.",
    "There now is your insular city of the Manhattoes, belted round by wharves as Indian isles by coral "
    "reefs—commerce surrounds it with her surf. Right and left, the streets take you waterward.",
]
AUSTEN = [
    "It is a truth universally acknowledged, that a single man in possession of a good fortune, must be "
    "in want of a wife.",
    "However little known the feelings or views of such a man may be on his first entering a "
    "neighbourhood, this truth is so well fixed in the minds of the surrounding families, that he is "
    "considered the rightful property of some one or other of their daughters.",
    "“My dear Mr. Bennet,” said his lady to him one day, “have you heard that Netherfield Park is let "
    "at last?”",
    "Mr. Bennet replied that he had not.",
    "“But it is,” returned she; “for Mrs. Long has just been here, and she told me all about it.”",
]

CONTAINER = """<?xml version="1.0"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
  <rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles>
</container>"""


def chapter(number, title, paragraphs):
    body = "".join(f"<p>{p}</p>\n" for p in paragraphs)
    return f"""<?xml version="1.0" encoding="utf-8"?>
<html xmlns="http://www.w3.org/1999/xhtml"><head><title>{title}</title>
<style>p {{ margin: 0 }}</style></head>
<body><!-- chapter {number} -->
<h1>{title}</h1>
{body}<p>Caf&eacute; &amp; cr&#232;me &#x2014; <em>entities</em> and<br/>breaks.</p>
</body></html>"""


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    titles = ["Loomings", "The Carpet-Bag", "The Spouter-Inn", "The Counterpane", "Breakfast", "The Street"]
    chapters = [chapter(i + 1, t, (MOBY * 6)[i:i + 14]) for i, t in enumerate(titles)]
    manifest = "".join(f'<item id="c{i}" href="text/ch%20{i}.xhtml" media-type="application/xhtml+xml"/>\n'
                       for i in range(len(chapters)))
    spine = "".join(f'<itemref idref="c{i}"/>\n' for i in range(len(chapters)))
    opf = f"""<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="id">
<metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
<dc:identifier id="id">ink-os-fixture</dc:identifier>
<dc:title>Moby-Dick; or, The Whale</dc:title><dc:creator>Herman Melville</dc:creator>
<dc:language>en</dc:language></metadata>
<manifest>
{manifest}</manifest>
<spine>
{spine}</spine></package>"""
    with zipfile.ZipFile(OUT / "moby-dick.epub", "w") as z:
        fixed = (1980, 1, 1, 0, 0, 0)  # reproducible archive
        def add(name, data, method):
            info = zipfile.ZipInfo(name, fixed)
            info.compress_type = method
            z.writestr(info, data)
        add("mimetype", "application/epub+zip", zipfile.ZIP_STORED)
        add("META-INF/container.xml", CONTAINER, zipfile.ZIP_DEFLATED)
        add("OEBPS/content.opf", opf, zipfile.ZIP_DEFLATED)
        for i, text in enumerate(chapters):
            add(f"OEBPS/text/ch {i}.xhtml", text, zipfile.ZIP_DEFLATED)

    # A hard-wrapped plain text file, as Project Gutenberg ships them.
    lines = ["PRIDE AND PREJUDICE", "", "Chapter 1", ""]
    for p in AUSTEN * 12:
        words, line = p.split(), ""
        for w in words:
            if len(line) + len(w) + 1 > 70:
                lines.append(line)
                line = w
            else:
                line = f"{line} {w}".strip()
        lines += [line, ""]
    (OUT / "Pride_and_Prejudice.txt").write_bytes("\r\n".join(lines).encode("utf-8"))
    print("wrote", *(p.name for p in sorted(OUT.iterdir())))


if __name__ == "__main__":
    main()
