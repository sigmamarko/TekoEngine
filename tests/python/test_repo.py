# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later
"""The repository itself: every source file names its licence, and the links in the
documents lead somewhere."""
import pathlib
import re

import pytest

REPO = pathlib.Path(__file__).resolve().parents[2]
OTHERS = {".git", ".venv", "assets", "data", "dist", "node_modules", "runs", "third_party", "__pycache__", ".pytest_cache"}
SOURCES = {".cpp", ".css", ".h", ".html", ".in", ".inc", ".js", ".py", ".sh", ".svg", ".yml"}


def files():
    todo = [REPO]
    while todo:
        for p in sorted(todo.pop().iterdir()):
            if p.is_dir():
                if (p.name not in OTHERS or p == REPO / "tests" / "data") and not p.name.startswith("build"):
                    todo.append(p)
            else:
                yield p


ALL = list(files())
DOCUMENTS = [p for p in ALL if p.suffix == ".md"]


def test_every_source_file_names_its_licence():
    own = [p for p in ALL if (p.suffix in SOURCES or p.name == "CMakeLists.txt") and "ISSUE_TEMPLATE" not in p.parts]
    assert len(own) > 80
    missing = [str(p.relative_to(REPO)) for p in own if "SPDX-License-Identifier:" not in p.read_text(encoding="utf-8")[:4000]]
    assert not missing


def anchors(path):
    """The names GitHub gives to a document's headings."""
    text = re.sub(r"```.*?```", "", path.read_text(encoding="utf-8"), flags=re.S)
    return {re.sub(r"[^\w\- ]", "", h.lower()).replace(" ", "-") for h in re.findall(r"^#+ +(.+?) *$", text, flags=re.M)}


@pytest.mark.parametrize("doc", DOCUMENTS, ids=lambda p: str(p.relative_to(REPO)))
def test_links_lead_somewhere(doc):
    text = re.sub(r"```.*?```", "", doc.read_text(encoding="utf-8"), flags=re.S)
    here = "https://github.com/sigmamarko/TekoEngine/blob/main/"
    for link in re.findall(r"\]\(([^)\s]+)\)", text) + re.findall(r'(?:src|href)="([^"]+)"', text):
        if link.startswith(here):
            path, anchor = REPO / link[len(here):], ""
        elif re.match(r"[a-z]+:", link):
            continue  # another site
        else:
            name, _, anchor = link.partition("#")
            path = doc.parent / name if name else doc
        assert path.exists(), f"{link}: no such file"
        assert not anchor or anchor in anchors(path), f"{link}: no such heading"
