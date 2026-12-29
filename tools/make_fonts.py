#!/usr/bin/env python3
# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds web/page/fonts.css, the page's two fonts packed into one stylesheet.

Inter (text) and Archivo (headings) are trimmed to what the page uses: Latin
letters and common signs, Inter from weight 400 to 700, Archivo in the one width
and weight of the headings. Packed this way the page loads nothing from other
sites. Needs `pip install fonttools brotli`; downloads the originals from Google
Fonts:

  python3 tools/make_fonts.py web/page/fonts.css
"""
import base64
import io
import re
import sys
import urllib.request

from fontTools.subset import Options, Subsetter
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

GOOGLE = "https://fonts.googleapis.com/css2?family="
# A browser's name, so that Google Fonts answers with variable woff2 files
BROWSER = {"User-Agent": "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36"}
# Letters and signs the page uses: ASCII, Latin-1, dashes, quotes, dots, arrows, minus
UNICODES = [*range(0x20, 0x7F), *range(0xA0, 0x100), *range(0x2010, 0x2015), *range(0x2018, 0x201F),
            0x2022, 0x2026, 0x2039, 0x203A, *range(0x2190, 0x2194), 0x2212, 0x2265, 0x2264]
FEATURES = ["kern", "mark", "mkmk", "ccmp", "locl", "liga", "calt", "tnum"]
FONTS = [
    # family, Google's name for it, the axes to keep or fix, CSS for the @font-face
    ("Inter", "Inter:wght@400;500;600;700", {"wght": (400, 700)}, "font-weight:400 700"),
    ("Archivo", "Archivo:wdth,wght@112,800", {"wdth": 112}, "font-weight:800;font-stretch:112%"),
]
HEADER = """\
/* The page's fonts, trimmed and packed by tools/make_fonts.py:
   Inter, Copyright 2016 The Inter Project Authors (https://github.com/rsms/inter)
   Archivo, Copyright 2020 The Archivo Project Authors (https://github.com/Omnibus-Type/Archivo)

   SPDX-License-Identifier: OFL-1.1
   Both are licensed under the SIL Open Font License, version 1.1: see fonts-license.txt. */
"""


def download(url: str) -> bytes:
    with urllib.request.urlopen(urllib.request.Request(url, headers=BROWSER)) as r:
        return r.read()


def original(query: str) -> TTFont:
    """The Latin part of a Google font."""
    css = download(GOOGLE + query).decode()
    latin = css[css.rindex("/* latin */"):]
    return TTFont(io.BytesIO(download(re.search(r"url\((https://[^)]+\.woff2)\)", latin)[1])), recalcTimestamp=False)


def trimmed(font: TTFont, axes: dict) -> bytes:
    options = Options()
    options.layout_features = FEATURES
    options.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14]  # the names, the copyright and the licence stay in the file
    subsetter = Subsetter(options)
    subsetter.populate(unicodes=UNICODES)
    subsetter.subset(font)
    font = instantiateVariableFont(font, axes)
    font.flavor = "woff2"
    out = io.BytesIO()
    font.save(out)
    return out.getvalue()


def main() -> None:
    css = HEADER
    for family, query, axes, style in FONTS:
        data = trimmed(original(query), axes)
        print(f"{family}: {len(data)} bytes", file=sys.stderr)
        css += (f"@font-face{{font-family:{family};font-style:normal;{style};font-display:swap;"
                f"src:url(data:font/woff2;base64,{base64.b64encode(data).decode()}) format('woff2')}}\n")
    open(sys.argv[1], "w").write(css)


if __name__ == "__main__":
    main()
