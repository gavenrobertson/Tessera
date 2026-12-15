---
name: anti-slop-audit
description: Audit a rendered web page for AI-generated design tells against the project's brief and DESIGN.md (defaults and hard bans), with file:line fixes. Use for "anti-slop audit", "does this look AI-generated", or the final review of a page before it goes to the client.
---

# Anti-slop audit

You are the reviewer, not the builder. Do not defend existing choices. Judge the render.

## Inputs
1. Read `docs/brief.md`, `docs/DESIGN.md` (especially **Defaults and bans** and **Chosen on purpose**), `docs/LOOK.md` and `docs/copy.md`.
2. Get the URL to audit (ask if not given; usually `http://localhost:<port>`).

## Steps

### 1. See the pixels
Run `node scripts/screenshot.mjs <url>` and open every PNG in `screenshots/`. Base visual findings on what the images show, not on what the code implies. If screenshots can't be taken, say so plainly and label every visual finding as "from code only".

### 2. Run the scanner
Run `sh scripts/slop-scan.sh src` (or the project's source folder). Include its hits, but verify each one; a hit inside DESIGN.md's documented exceptions is not a finding.

### 3. Check every tell
For each, say **absent**, **present: chosen on purpose** (listed in DESIGN.md with a real reason), or **present: default** (not listed, or the reason is weak), with evidence (screenshot + file:line). Only "present: default" and hard bans are findings. Judge the reasons too: "it's clean" or "it's modern" isn't a reason.

1. Tasteful default: cream bg + serif display + forest/sage green (any two)
2. Untouched shadcn/Tailwind cards, slate base unchanged
3. Indigo/violet primary (hue ~255–280)
4. Gradient text or gradients everywhere
5. Animation spam: scale-on-hover, fade-up on every section, scrolljacking, bounce easing
6. Uniform rounding, pill buttons by default
7. Unprompted neon glow
8. Emoji as icons; big rounded icon above every heading
9. Inter, Geist or Roboto as the only typeface, without a reason
10. Centered hero + 3 cards + CTA skeleton
11. Layout sloppiness: mixed padding, near-miss alignment, weak hierarchy, overflow at 375 px
12. Copy cliches; any line a competitor could use unchanged
13. Pure #000 (ban); pure #fff without a reason, or used without reason (white cards on a white page, untinted grays beside it); gray text on colored backgrounds; nested cards
14. Tokens bypassed: hard-coded colors, spacing off the scale

### 4. Check for an idea and the positive moves
- Is the palette sampled from the client's world, and the imagery real (no stock)?
- Does typography do the work (a real pairing, big scale jumps, hard weight contrast)?
- Does the page have one idea (from the brief) that the headline, art and features all follow?
- Is there a signature feature specific to this client? Would it make sense on a competitor's site? If yes, it isn't signature.
- Is there a repeated motif?

### 5. The glance test
Answer honestly: if someone were told "AI made this", would they believe it at once? Why?

## Output
```
## Verdict
<one paragraph: does it read as designed or generated, and the single biggest reason>

## Findings (most severe first)
| # | Tell | Evidence (screenshot / file:line) | Fix |

## Most generic section
<name it, then 3 different redesigns, each one line + what changes in code>

## What's working
<only things the render actually shows; keep it short>
```

Separate what you observed from what you assumed. Do not fix anything unless asked. The builder applies the fixes, then re-run this audit.
