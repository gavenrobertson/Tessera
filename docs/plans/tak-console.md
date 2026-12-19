# Plan: TAK Server console screenshots

## Goal
Proof from the server's side. The Live picture shows what Tessera's tablet received; two screenshots of TAK Server's own admin console show the server saw the same session: three Tessera clients connected over TLS, and the version it reports. This supports the brief's primary action (read the code on GitHub) by showing the work against the real thing.

## Approach
- Placement: inside `#picture`, after the caption. A small label `[ Server side ]`, one line of copy, then two figures in a row from 768 px (stacked on phones), each with a caption.
  - Client Dashboard, cropped to its table: RAVEN-2, RAVEN-3 and TABLET over TLS, with messages processed.
  - Metrics Dashboard, cropped to its top cards: version 5.7-RELEASE-14, clients connected.
- Re-shoot during a fresh live run, so the phones show green with current report times. Crop out empty page; no edits to what the console shows.
- Frames: 1px `--ink-soft` border like the terminals, no shadow, no rounded corners. The screenshots keep TAK's own colors; they are evidence, not decoration.
- Files: WebP at 2x, with `width`/`height` set to avoid layout shift, `loading="lazy"`, real `alt` text describing what each shows. Target under 120 KB each; the Worker bundle stays far under its 3 MB limit.
- No motion.

## Files touched
- `site/img/tak-clients.webp`, `site/img/tak-metrics.webp` (new)
- `site/index.html`, `site/style.css`
- `docs/copy.md` (label, line, captions, alt text)
- `scripts/build-worker.mjs` if it doesn't pack `.webp` yet
- `README.md` (one line on the console shots)

## Risks / open questions
- TAK's UI is light grey and blue on a dark-ink page; a crop with a thin border should keep it from looking pasted in. Check at all widths.
- At 375 px the client table is small; the crop must keep callsigns legible, or the phone gets a tighter crop.
- The screenshots show a localhost session; the caption says so plainly.

## As built (after review)
The first version used full 1440 px shots in sideways-scrolling frames. Review found the text about 7 px on phones, so both shots were redone at phone scale:
- Client Dashboard shot at 460 px, trimmed with TAK's own Column Preferences to Health, Username, Last Report, Processed and Protocol, cropped from the table header to the version footer.
- Metrics Dashboard cropped to its version card. Its page doesn't reflow at phone width, so the card is shot at 1440 px.
- No scroll frames or extra tab stops. The two sit side by side from 1024 px; `Server side` is a `.label` subhead under a rule, not a second eyebrow.

## Done when
- [x] Screenshots at 375 / 768 / 1440 reviewed, flaws fixed
- [x] `scripts/slop-scan.sh` clean
- [x] Defaults and bans checked by eye
- [x] Real copy in
