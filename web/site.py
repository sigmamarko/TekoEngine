#!/usr/bin/env python3
# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes web/site/ out of web/dist/ (see build.sh): the files behind the page's own
web address, https://sigmamarko.github.io/TekoEngine/.

GitHub lets browsers keep each file for ten minutes. Right after a change, someone
could get the new page with an old script, which breaks it. So everything the page
loads goes into a folder named after its content: a changed page has new addresses.
"""
import hashlib
import pathlib
import re
import shutil

WEB = pathlib.Path(__file__).resolve().parent
DIST, SITE = WEB / "dist", WEB / "site"
STAY = {"index.html", "icon.svg", "icon.png", "preview.jpg", "LICENSE.txt", "THIRD_PARTY.txt"}


def main():
    loaded = sorted(p for p in DIST.iterdir() if p.name not in STAY)
    content = hashlib.sha256()
    for top in loaded:
        for p in sorted(top.rglob("*")) if top.is_dir() else [top]:
            if p.is_file():
                content.update(f"{p.relative_to(DIST).as_posix()}\n{p.stat().st_size}\n".encode() + p.read_bytes())
    version = "v" + content.hexdigest()[:12]

    shutil.rmtree(SITE, ignore_errors=True)
    (SITE / version).mkdir(parents=True)
    for name in STAY:
        shutil.copy(DIST / name, SITE)
    for top in loaded:
        (shutil.copytree if top.is_dir() else shutil.copy)(top, SITE / version / top.name)

    # index.html names these files in its tags, and the fonts in its first script
    names = "|".join(re.escape(p.name) + ("/" if p.is_dir() else "") for p in loaded)
    text = (SITE / "index.html").read_text(encoding="utf-8")
    text = re.sub(rf"""((?:href|src)(?:=| = )["'])(?=(?:{names}))""", rf"\g<1>{version}/", text)
    (SITE / "index.html").write_text(text, encoding="utf-8")

    links = re.findall(r"""(?:href|src)(?:=| = )["']([^"'#:]+)["']""", text)
    missing = [link for link in links if not (SITE / link).is_file()]
    assert len(links) > 25 and not missing, f"index.html names files that do not exist: {missing}"
    print(f"{SITE}: index.html loads {len(links)} files, the changing ones from {version}/")


if __name__ == "__main__":
    main()
