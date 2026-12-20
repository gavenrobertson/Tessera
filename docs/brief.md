# Brief: Tessera

A one-page site for Tessera, a C++20 Cursor on Target (CoT) library and CLI. It's a portfolio piece: the site exists to show how the library was built, not to sell anything.

## Who it's for
- **Primary visitor:** a hiring manager or senior engineer at a defense or public-safety software company, on a laptop, following a link from a résumé or GitHub profile. They have about 90 seconds. They know or half-know TAK. They want to see judgement: what was built, how it was tested, what was left out and why.
- **Secondary visitors:** an engineer who found the repo and wants to know if the library fits their project; the author, pointing people at it.

## The one action
> Open the code on GitHub.

## Supporting actions (in priority order)
1. Try to break a message and see what the validator says (the signature feature).
2. See the CLI talking over multicast and to a TAK Server.
3. Read the review: what an independent review found and how each was fixed.

## Tone
Three words: exact, plain, a little dry.
Not this: hype, "mission-critical" defense-marketing, startup landing page.

## The one idea
> "Check every tablet."

Polybius (*Histories* 6.34) describes how a Roman camp passed the night's watchword on a wooden tablet, a *tessera*, from unit to unit. Every tablet had to come back to the tribune before dark. If one didn't, he could tell from the marks on the others which unit had failed. Tessera does the same for CoT: every message is checked before anything trusts it.

## Reference
- MIL-STD-2525 symbol frames: friendly rectangle, hostile diamond, neutral square, unknown quatrefoil. Take their shapes and their fixed affiliation colors. They are the motif.
- Military grid (MGRS) map sheets: the 1 km grid, marginal grid labels and the tick marks along the sheet edge. Take the grid and the label style, not the map.

## Constraints
- **Content maintained:** none; updated when the library changes.
- **Existing brand assets:** none.
- **Tech / hosting:** static HTML, CSS and a little JS in `site/`. Fonts are self-hosted. Any static host works (GitHub Pages or Cloudflare Pages).
- **Budget / timeline:** small; one pass.
- **Must keep:** links to the repo and README.

## Trust signals we can actually use
- 53 test cases with 284 assertions, plus a CLI script; ASan/UBSan and a libFuzzer run in CI; GCC with `-Werror`.
- An independent review found 10 bugs; all fixed, each with a regression test where practical.
- Real captured output from the CLI and validator (no mock-ups).
- Tested against `openssl s_server` with mutual TLS.

## Signature feature
**"Break the tablet":** a real CoT message with six ways to tamper with it (empty uid, latitude 95, stale before start, a repeated attribute, an escape character in the remarks, a second root element). Pick one and see the exact output of `tessera validate` for it. The output is captured from the real binary when the site is built, not written by hand.
