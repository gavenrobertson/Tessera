# Plan: Live picture and in-browser validator

## Goal
Show Tessera doing the job a TAK network does: several devices sending positions through a real TAK Server, each one seeing the others on a map. Then let a visitor write their own CoT and have the real C++ parser check it in the browser. Both are proof for the one primary action in `docs/brief.md`: open the code on GitHub.

## Approach

### 1. A real TAK Server session, recorded
- `site/demo/capture_tak.py` runs [taky](https://pypi.org/project/taky/), an open-source TAK Server, in a temporary folder. It uses TLS with client certificates on a local port, with a temporary PKI made by `openssl`.
- Four simulated devices, each one a real `build/tessera send --tak ...` process with its own client certificate:
  - RAVEN-2: friendly patrol walking a route.
  - RAVEN-3: friendly, following RAVEN-2.
  - VIPER-1: hostile marker, placed once and then moved.
  - A neutral marker.
- One more client, `build/tessera listen --tak ...`, is the "tablet" on the map. It records every message the server relays to it, with a receive time.
- The script writes `site/demo/picture.js` (`window.TESSERA_PICTURE`): the units' tracks, the raw XML of each relayed message and the listener's lines. Nothing on the page is invented; the page only replays the recording.
- `send` and `listen` already take `tls://` endpoints with client certificates, so the CLI needed no change. The TLS connection now sends a close_notify when it closes, which taky logs as a clean disconnect.

### 2. "Live picture" section (after On the wire)
- **Layout:** the section label and intro in the content column. Below them, one wide panel (`.wide`):
  - Left, most of the width: a square map sheet on the map grid, drawn in SVG, with the units as 2525 frames (rectangle friend, diamond hostile, square neutral), each with a callsign label and a short trail.
  - Right: a dark log panel (the existing `.console` style) with the listener's real lines, newest at the bottom, and the XML of the selected message.
  - On mobile the map comes first and the log sits below it.
- **Motion:** when the section scrolls into view, the recording replays at real speed or faster. Each relayed message is a packet that travels device → server → tablet before the unit moves to its new point. There are Pause/Play and Replay buttons (WCAG 2.2.2), and clicking a unit shows its last message.
- **Reduced motion and no JS:** the map shows the final positions with full trails, and the log is a plain list.
- **Tokens:** existing affiliation colors, `--grid`, `--line`, the console tokens. No new colors.

### 3. Write your own (in Break the tablet)
- Add an eighth option to the tamper row: "Write your own". It turns the XML panel into an editable textarea, which starts with the current message.
- `src/cot.cpp` and pugixml compiled to WebAssembly with Emscripten (`wasm/CMakeLists.txt` or a script, output `site/wasm/tessera.{js,wasm}`). It exposes one function that returns the same lines `tessera validate` prints.
- The wasm loads only when the visitor picks "Write your own". While it loads, the verdict shows the neutral "Checking…" state. Each edit is validated live (debounced), and the verdict frame morphs as it does now.
- Without JS or wasm, the option isn't shown.

## Files touched
- `tools/tessera_cli.cpp` (only if `--tak` is missing), `wasm/` build files, `site/wasm/*`
- `site/demo/capture_tak.py`, `site/demo/picture.js`
- `site/index.html`, `site/style.css`, `site/app.js`
- `docs/copy.md` (new section copy), `docs/DESIGN.md` (motion entries), `README.md`
- `scripts/build-worker.mjs` (serve `.wasm` as `application/wasm`)

## Risks / open questions
- **taky and ATAK:** taky's TLS setup and its handling of our messages are unknown until tried. If it fails, the fallback is a small relay written in the capture script, which would be labeled honestly on the page as "a minimal relay, not a TAK Server".
- **wasm size:** `std::format` and iostreams can make it large. Target: under 300 KB gzipped, loaded only on demand.
- **Worker size limit:** wasm files are embedded in the Worker script. They need to stay within the free plan's 3 MB limit.
- The map isn't a real map: a grid sheet with MGRS-style labels, matching the site. No map tiles, so no third-party requests.

## Done when
- [x] The capture runs end to end against taky and is reproducible
- [x] Screenshots at 375 / 768 / 1440 reviewed, flaws fixed, and a fresh pass finds nothing new
- [x] `sh scripts/slop-scan.sh site` clean
- [x] Defaults and bans checked by eye
- [x] Real copy, in `docs/copy.md` first
- [x] Reduced motion, visible focus, AA contrast, keyboard use of the map and editor
- [x] Deployed, and checked on the live URL

## Update: official TAK Server

The recording now runs through the official TAK Server 5.7-RELEASE-14 (`takserver/`) instead of taky, with `TAK_SERVER` and `TAK_CERTS` set. Each phone holds one `tessera send --stream` connection, because TAK Server drops reports from a client that connects, sends and hangs up at once. taky is still the default when `TAK_SERVER` is unset.
