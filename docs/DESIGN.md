# Design system: <Client>

> Written during the "Lock the system" step (prompt 2 in `docs/prompts.md`). Every screen follows this file. Change it on purpose, never by drift.

## Direction
One sentence: the concept.
<e.g. "A neighborhood print shop: letterpress headlines, kraft-paper warmth, ink-black text, one vermilion accent.">

**Reference:** <site / photo in references/> — take its <type scale / grid / color>, not its layout.

**Directions considered and rejected:** <the safest one or two from the kickoff, and why they were AI-default territory>

## Tokens
```css
:root {
  /* Neutrals are tinted toward the accent hue. No pure #000.
     Pure white is fine where it's chosen (see Chosen on purpose). */
  --ink:        oklch(22% 0.02 40);
  --ink-soft:   oklch(38% 0.02 40);
  --paper:      oklch(96% 0.015 80);
  --paper-deep: oklch(91% 0.02 80);
  --accent:     oklch(62% 0.19 35);
  --accent-ink: oklch(40% 0.15 35);   /* text on accent-tinted surfaces, not gray */
  --line:       oklch(82% 0.02 60);

  --font-display: "<Display font>", <fallback>;
  --font-body:    "<Body font>", <fallback>;
  --font-mono:    "<Mono font, optional>", ui-monospace, monospace;

  --space-1: 4px;  --space-2: 8px;  --space-3: 12px; --space-4: 20px;
  --space-5: 32px; --space-6: 52px; --space-7: 84px;

  --radius-input: 2px;
  --radius-none:  0;

  --ease-out: cubic-bezier(0.2, 0.7, 0.2, 1);
  --dur-fast: 150ms;
  --dur-reveal: 600ms;
}
```

## Type
- **Display:** <font> — <reason it fits the direction>
- **Body:** <font> — <reason>
- **Mono / labels (optional):** <font> — for small bracketed "system" labels, times, numbers
- Scale jumps of 3x or more between hero and body. Weights contrast hard (e.g. 300 vs 800).
- Body line length 60–75 characters. Body size at least 16 px on mobile.

## Layout
- Spacing comes only from the scale above.
- Grid: <e.g. 12 columns, asymmetric — content often sits in cols 2–8 with a narrow rail on the right>.
- Radius: `--radius-input` on inputs, 0 on sections and images. No pill buttons.
- Don't wrap everything in cards. Never nest cards.
- Hero is **not** a centered headline over a button, unless it's listed under Chosen on purpose.

## Color rules
- One accent. It's for the primary action and one or two moments, not decoration.
- Text on colored backgrounds uses a darker shade of that background, never gray.
- Contrast: body text at least 4.5:1, large text at least 3:1.

## Motion
- One staggered page-load reveal. No fade-up on every section.
- Hover = color or underline change. Never scale.
- No bounce or elastic easing. No scrolljacking.
- Respect `prefers-reduced-motion`: reveal becomes instant.

## Signature
- **The one idea:** <from the brief>
- **Signature feature:** <e.g. a live counter, a before/after slider, a working demo>
- **Repeated motif:** <dots / paper / stamps / blueprint lines> — used in the art, one display moment, and the labels.
- **Imagery:** the owner's own photos and work first. Then public-domain art (e.g. The Met Open Access / CC0) treated in the brand color, each with a small credit caption. No stock photos.

## Defaults and bans
Why each of these is listed, and what to do instead: `docs/LOOK.md`.

The problem is never one font or color. It's picking **whatever is most likely** without deciding. So there are two tiers.

### Defaults: allowed only on purpose
Any of these can be the right call. None of them may be used *because it's the default*. To use one, add a line under **Chosen on purpose** below saying why it fits this brief, better than the alternatives you considered. No line, no use.

**Type**
- Inter, Roboto or Geist (fine as a deliberate body or UI face; not as the only typeface by reflex)
- Italic serif display headline

**Color**
- Cream background, serif display, forest/sage-green primary (watch for any two together)
- Indigo / violet primaries (`indigo-*`, `violet-*`, `#6366f1`, hue ~255–280)
- Gradients and gradient text (`bg-clip-text text-transparent`)
- Glow shadows on dark backgrounds
- Pure white `#fff`: fine as a page or surface color, or as text on dark or accent fills. Within reason: say where it's used, keep the other neutrals tinted, don't stack white cards on a white page, and avoid stark white text on near-black for long reading

**Components & layout**
- Stock shadcn/Tailwind styling (`rounded-lg border bg-card shadow-sm`, slate base)
- Large uniform rounding (`rounded-2xl`), pill buttons
- Centered hero + 3 feature cards + CTA
- An icon above every heading

**Motion**
- Fade-up reveals on sections; hover scale

**Fine when they fit:** mesh/aurora backgrounds, bento grids, glassmorphism.

### Chosen on purpose
<One line per default used, e.g.:>
- <White page background: the product screenshots are the color; everything else stays quiet. Text is tinted near-black, borders tinted gray.>
- <Inter for body and UI: the product is a dense data tool, and Inter's tabular figures and x-height hold up at 13 px. Display is <font>.>

### Hard bans
Almost never right, whatever the brief:
- Emoji as icons
- Pure black `#000` (use a tinted near-black)
- Gray text on colored backgrounds (use a darker shade of that color)
- Nested cards
- Bounce/elastic easing; scrolljacking; animating every element
- Mixed padding, near-miss alignment, text overflow
- Filler copy: "Unleash", "Supercharge", "Seamless", "Elevate", "Empower", "Journey", "Boost your workflow"; any line a competitor could use unchanged

Add to either tier when a new default shows up. The fingerprint moves over time.
