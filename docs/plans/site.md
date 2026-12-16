# Plan: Tessera project page

## Goal
One page that gets a hiring manager or engineer from a résumé link to the code in about 90 seconds. Before they click "Open the code on GitHub", they should see proof of how it was built: a validator they can poke at, real CLI output, and the review that found 10 bugs.

## Approach
- **Sections, in order:** header, hero, the tablet (story), Break the tablet (signature), On the wire, The review, Use it, footer. Copy from `docs/copy.md`.
- **Layout:** 12-column grid on the map-grid background; content in columns 2–8 and a mono-label rail on the right (DESIGN.md Layout). On mobile, a single column, with the rail folding under each section heading.
- **Motif:** inline SVG MIL-STD-2525 frames. In the hero rail they form a legend of the four affiliations. In the demo, the verdict is a friendly rectangle or a hostile diamond. In the review list, a diamond turns into a rectangle for each fix. The favicon is a friendly frame.
- **Signature data:** `site/demo/build.sh` writes the seven message variants and runs the real `build/tessera validate` on each. It stores the XML and the exact stdout/stderr in `site/demo/demo.json`. The page renders it; with no JS, all seven are listed. The transcripts in On the wire are pasted from real runs in this session.
- **Motion:** only the frame-outline draw on load; reduced motion shows them drawn.
- **Tech:** static `site/index.html`, `site/style.css`, `site/demo.js`, self-hosted woff2 fonts (OFL). No framework, no build step except the demo capture.

## Files touched
- `site/index.html`, `site/style.css`, `site/demo.js`, `site/fonts/*`, `site/demo/*`, `site/favicon.svg`

## Risks / open questions
- The demo JSON can drift from the library. `build.sh` regenerates it, and a CI step could check it later.
- The deploy target isn't chosen yet. Any static host works.

## Done when
- [ ] Screenshots at 375 / 768 / 1440 reviewed, flaws fixed, and a fresh pass finds nothing new
- [ ] `sh scripts/slop-scan.sh site` clean
- [ ] Defaults and bans checked by eye
- [ ] Real copy everywhere; demo output from the real binary
- [ ] Reduced motion, visible focus, AA contrast
