# Project rules

## Read before any UI work
1. `docs/brief.md`: who the site is for, the one primary action, tone, constraints.
2. `docs/DESIGN.md`: tokens, type, spacing, motion, **Defaults and bans**. Every screen follows it. A default (Inter, indigo, a centered hero...) is allowed only if it's listed under Chosen on purpose.
3. `docs/copy.md`: voice rules and banned phrases. Use real copy from there, never filler. (A v0 skeleton uses labelled placeholder blocks, never fake marketing copy.)
4. `CODING_STANDARDS.md`: how code uses the tokens.
5. `docs/LOOK.md`: what makes a site look AI-generated, and what to do instead.

If `docs/brief.md` or `docs/DESIGN.md` still has `<placeholders>`, stop and follow `docs/prompts.md` from the first unfinished step. Do not invent a brief or a design system on the fly. The workflow order lives in `docs/prompts.md`.

## How work happens
- **Plan first.** For any feature or new page, write `docs/plans/<feature>.md` from `docs/plans/_template.md` (or use the spec/ticket from `/to-spec` and `/to-tickets` on bigger builds) and wait for approval before coding.
- **Small steps.** Build one section or feature at a time against the plan and DESIGN.md.
- **v0 before polish.** New pages start as a skeleton (layout, tokens, placeholder blocks). Don't add detail until the structure is approved.
- **Use the tokens.** Colors, spacing, radius and fonts come from the CSS variables in DESIGN.md. No new hex values, no one-off spacing.

## Definition of done for any screen
A screen is not done until all of these are true:
1. Screenshotted at **375 px, 768 px and 1440 px** (`node scripts/screenshot.mjs <url>`), and you looked at the PNGs, not just the code.
2. Every flaw you saw in hierarchy, spacing, alignment, contrast and overflow is fixed, and a fresh pass finds nothing new.
3. `sh scripts/slop-scan.sh src` reports no hits, or each remaining hit is justified in DESIGN.md.
4. Checked by eye against Defaults and bans in DESIGN.md, since the scanner can't see layout patterns like "centered hero + 3 cards".
5. `prefers-reduced-motion` respected; keyboard focus visible; text contrast at least WCAG AA.

Report what you checked and what you changed. Don't call your own work good. Say what the render shows.

## Review
The builder doesn't grade its own work. Reviews run in a fresh session or subagent: `anti-slop-audit` for the render, `/code-review` for the code.

## Attribution
Never add Co-Authored-By trailers, "Generated with Claude Code", or any AI or Claude attribution to commits, PR descriptions, code comments or files.

## Keep this file short
Taste lives in `docs/DESIGN.md`. Reusable process lives in `.claude/skills/`. Don't turn a one-off fix into a permanent rule here.
