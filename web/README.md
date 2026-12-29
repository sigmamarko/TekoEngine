# The browser version

`page/` is the page, and `build.sh` adds the engine compiled to WebAssembly. The result
in `web/dist/` is a set of plain files for any web server. What the page can do is in
[docs/PLAYING.md](../docs/PLAYING.md).

When a change on `main` passes the engine's and the page's checks, GitHub puts the page at
<https://sigmamarko.github.io/TekoEngine/>. For that, `site.py` moves everything the page
loads into a folder named after its content, so that a browser never mixes an old and a
new version.

## Build and try it

You need [Emscripten](https://emscripten.org), on Ubuntu 24.04:

```bash
sudo apt-get install emscripten
```

```bash
web/build.sh
```

```bash
python3 -m http.server 8765 --bind 127.0.0.1 -d web/dist
```

Then open <http://127.0.0.1:8765>. After a change in `page/` alone, copying is enough:
`cp -R web/page/. web/dist/`.

## Test it

The first test needs only Node.js; the second plays through the page in a browser
and needs Playwright with Chromium (`npm install playwright && npx playwright install
chromium`). It expects the page on port 8765, as above.

```bash
node tests/web/test_node.js
```

```bash
node tests/web/test_ui.js
```

## How it fits together

| File | What it is |
|---|---|
| `teko_web.cpp` | The engine's functions for the page: legal moves, a move to play, an analysis, a threat. They return JSON. |
| `page/index.html`, `style.css` | The page and its looks |
| `page/js/` | The page's program, one file per topic |
| `page/engine/engine-worker.js` | Runs the engine in the background, so that the board stays responsive |
| `page/shared/` | What the tools and tests use too: the review's rules (`review-core.js`), the human opening book, the opening names |
| `page/fonts.css` | The two fonts, packed by `tools/make_fonts.py` |
| `page/icon.png`, `preview.jpg` | Pictures, made by `tools/make_images.js` |

The files in `page/js/` build on each other in this order, and none needs a later one:

1. `config` (fixed settings), `chess` (moves without the engine), `state` (the game and
   your settings, kept in the browser), `ui` (small helpers)
2. `engine` (talks to the worker), `game` (whose turn, how it ended, what may be
   moved), `ratings`, `sound`
3. Drawing: `board`, `coach`, `panels`, `status`, `review-card`, and `render`, which
   draws them all
4. Doing: `pgn`, `explore`, `history`, `review`, `play`
5. Listening: `input` (the board), `controls` (every button and key), and `main`, which
   starts it all

The engine is built for one thread (`TEKO_SINGLE_THREAD`), because a page can use
several only with special server settings.
