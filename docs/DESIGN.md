# Design system: Tessera

> Every screen follows this file. Change it on purpose, never by drift.

## Direction
A map sheet from a field kit: cool grid paper, near-black ink, MGRS grid labels in the margins, and MIL-STD-2525 frames as the only shapes. Color appears only where a frame's meaning calls for it.

**Reference:** MIL-STD-2525 symbol frames (shapes and fixed affiliation colors); MGRS map sheets (1 km grid, marginal labels, edge ticks). See `docs/brief.md`.

**Directions considered and rejected:**
- *Dark terminal* (black page, green or cyan mono, glowing prompts) is the default for every CLI tool site, and it puts glow on dark backgrounds.
- *Defense marketing* (stencil type, olive drab, camo textures, a hero photo of a soldier) is a cliché, and it's the wrong signal for an engineering portfolio.

## Tokens
```css
:root {
  /* Neutrals tinted toward the friendly-blue hue (~235). */
  --ink:          oklch(21% 0.02 250);
  --ink-soft:     oklch(40% 0.02 250);
  --paper:        oklch(97.5% 0.006 235);
  --paper-deep:   oklch(93.5% 0.01 235);
  --grid:         oklch(88% 0.025 235);   /* 1 km grid lines */
  --line:         oklch(80% 0.02 240);

  /* 2525 affiliation colors, darkened enough to carry text on paper. */
  --friend:       oklch(48% 0.13 235);    /* the one accent: primary action, links */
  --friend-ink:   oklch(36% 0.09 235);    /* text on friend-tinted fill */
  --friend-fill:  oklch(90% 0.05 225);    /* 2525 friendly frame fill (crystal blue) */
  --hostile:      oklch(52% 0.18 25);     /* rejected / error only */
  --hostile-fill: oklch(90% 0.05 20);     /* 2525 hostile fill (salmon) */
  --hostile-ink:  oklch(38% 0.14 25);
  /* Text on the dark --ink code panels. */
  --friend-on-ink:  oklch(82% 0.08 225);
  --hostile-on-ink: oklch(74% 0.14 25);
  --ok-on-ink:      oklch(84% 0.10 150);
  --soft-on-ink:    oklch(72% 0.02 250);  /* captions and dim lines on panels */

  --neutral-fill: oklch(91% 0.07 145);    /* 2525 neutral fill (bamboo green), motif only */
  --unknown-fill: oklch(94% 0.09 100);    /* 2525 unknown fill (light yellow), motif only */

  --font-display: "Barlow Condensed", "Arial Narrow", sans-serif;
  --font-body:    "IBM Plex Sans", system-ui, sans-serif;
  --font-mono:    "IBM Plex Mono", ui-monospace, monospace;

  --space-1: 4px;  --space-2: 8px;  --space-3: 12px; --space-4: 20px;
  --space-5: 32px; --space-6: 52px; --space-7: 84px; --space-8: 136px;

  --radius-input: 2px;
  --radius-none:  0;

  --ease-out: cubic-bezier(0.2, 0.7, 0.2, 1);
  --dur-fast: 150ms;
  --dur-reveal: 600ms;
}
```

## Type
- **Display:** Barlow Condensed 800, uppercase, tight tracking. It has the narrow, plain letterforms of map marginalia and sign lettering, without the military-stencil cliché.
- **Body:** IBM Plex Sans 400/600. It was drawn for engineering documentation, and it pairs with Plex Mono.
- **Mono:** IBM Plex Mono 400/500. Used for XML, terminal output, and the bracketed grid-style labels (`[ 16S EB 040 160 ]`, `[ a-f-G-U-C ]`).
- Hero 64–156 px (`clamp(64px, 11vw, 156px)`) vs body 17–20 px: about 8x. Weights 400 vs 800.
- Body line length 60–72 characters. Body at least 17 px on mobile.

## Layout
- Spacing only from the scale above.
- Grid: 12 columns. Content sits in columns 2–8, with a 3-column rail on the right for mono labels and frames. Sections alternate which side the heavy element sits on.
- The page background is the map grid: 1 km squares (`--grid` lines every 96 px), with grid numbers in the left margin on wide screens.
- Radius 0 everywhere; `--radius-input` on buttons. No pill buttons, no cards. Sections are separated by grid rules and edge ticks.
- The hero is left-aligned, with the headline on the grid and the frame motif in the rail. Not centered.

## Color rules
- One accent: `--friend`. It's for the GitHub link, other links and the friendly frame.
- `--hostile` means rejected and appears only on validator errors and the hostile frame. It's state color, not decoration.
- Neutral and unknown fills appear only inside the 2525 frame legend.
- Text on a tinted fill uses that hue's `-ink` shade, never gray.
- Contrast: body at least 4.5:1, large text at least 3:1. Computed with the WCAG formula from the oklch values:
  - `--ink` on `--paper`: 16.5
  - `--ink-soft` on `--paper-deep`: 7.6
  - `--friend` on `--paper`: 5.8; on `--paper-deep`: 5.1
  - `--friend-ink` on `--friend-fill`: 7.9
  - `--hostile-ink` on `--hostile-fill`: 7.8
  - `--hostile` on `--paper`: 5.6
  - on `--ink` panels, `--paper`: 16.5; `--friend-on-ink`: 10.3; `--hostile-on-ink`: 7.2; `--ok-on-ink`: 11.2; `--soft-on-ink`: 7.2
- Plain `--hostile` is never used on `--ink` (2.9:1).

## Motion
The client asked for rich interaction and animation (Dec 2026), so motion is a feature here, not decoration. Every animation shows something true about the library:
- **Load:** the header logo draws its frame, X and fill. The headline wipes in line by line, and the four legend frames draw their outlines in turn.
- **Crosshair:** over the hero grid, a thin crosshair follows the pointer with a mono MGRS-style readout. Pointer devices only.
- **Break the tablet:** choosing a tamper strikes through the old value and types the new one. The verdict goes neutral ("Checking…") while the validator output types out, then the frame morphs to a rectangle (accepted) or a diamond (rejected). Until the visitor picks an option, the demo steps through the options on its own while it's on screen. A **Pause** button stops it (WCAG 2.2.2). Screen readers get one status message per result.
- **The tablet story:** seven cohort tablets fill in one after another, as each comes back.
- **On the wire:** the terminals replay real captured sessions when scrolled into view. A packet travels the link between sender and listener for each send. There's a Replay button.
- **Write your own:** the eighth option in Break the tablet turns the message into an editor. Each edit is checked, after a 250 ms pause, by the real parser compiled to WebAssembly. The output appears at once, without typing, and the frame morphs as for the other options. The wasm loads only when the option is picked.
- **Live picture:** a session recorded through taky replays at its recorded timing when the map scrolls into view, about 10 s in all. Each report is a packet that travels phone, then taky, then tablet in the relay strip. Then the unit appears (scales in), moves along its dashed trail (700 ms) or, for TGT-01, pulses as it is reclassified from unknown to hostile. The log scrolls to its newest line. There are Pause and Replay buttons (WCAG 2.2.2). Clicking a unit shows its last relayed message.
- **Review:** each of the 10 hostile diamonds morphs into a friendly rectangle as the list scrolls in, and a counter runs from 0 to 10 fixed.

Rules:
- Easing is `--ease-out` only. No bounce or elastic, and no scrolljacking. Scroll position never moves on its own.
- Hover changes color, underline or outline. Never scale.
- Animations run once when their section first comes into view (IntersectionObserver). The one exception is the demo's auto-cycle, which runs only while on screen and has a Pause button.
- `prefers-reduced-motion`: everything appears in its final state, terminals show the full transcript, the demo does not cycle, and the live picture shows every unit at its last position with its full trail.
- Without JS, every section shows its final content: the message, all seven outputs, the full transcripts and the final live picture. `site/demo/capture.py` and `site/demo/capture_tak.py` write them into `index.html`. "Write your own" needs JS and WebAssembly, so it isn't shown without them.

## Signature
- **The one idea:** "Check every tablet."
- **Signature feature:** "Break the tablet", the interactive validator with output captured from the real binary.
- **Logo:** `site/brand/`. A 2525 friendly-infantry frame that is also a Roman tessera: the left triangle in `--friend` (a send arrow), and a cord hole on the right. The SVG files use hex equivalents of the tokens (`#121a22` ink, `#0b6aa0` friend, `#f3f6f9` paper), because standalone SVGs can't read CSS variables. On load, the header mark draws its frame, then the X, then fills in.
- **Repeated motif:** MIL-STD-2525 frames. Friendly rectangle = valid, hostile diamond = rejected. They appear in the hero rail, as the demo's verdict, as list bullets in the review section, as the units on the live picture's map, and as the favicon.
- **Imagery:** no photos. Inline SVG frames, the grid, and real terminal output.

## Defaults and bans
Why each of these is listed, and what to do instead: `docs/LOOK.md`.

### Defaults: allowed only on purpose
**Type**
- Inter, Roboto or Geist (fine as a deliberate body or UI face; not as the only typeface by reflex)
- Italic serif display headline

**Color**
- Cream background, serif display, forest/sage-green primary (watch for any two together)
- Indigo / violet primaries (`indigo-*`, `violet-*`, `#6366f1`, hue ~255–280)
- Gradients and gradient text (`bg-clip-text text-transparent`)
- Glow shadows on dark backgrounds
- Pure white `#fff`

**Components & layout**
- Stock shadcn/Tailwind styling (`rounded-lg border bg-card shadow-sm`, slate base)
- Large uniform rounding (`rounded-2xl`), pill buttons
- Centered hero + 3 feature cards + CTA
- An icon above every heading

**Motion**
- Fade-up reveals on sections; hover scale (sections here never fade up; motion is limited to the moments listed under Motion)

### Chosen on purpose
- `linear-gradient` on the live picture's map (`.map` in `style.css`): two hard-stop gradients draw 1 px `--grid` lines whose spacing is a percentage of the sheet (one cell is 250 m). It is a ruled grid, not a color gradient. The page's own grid uses an SVG tile instead, because its spacing is fixed in pixels.
- Dark code panels: terminal output and XML sit on `--ink` panels with `--paper` text, because that's how a reader expects to see real terminal output. There is no glow, and the page itself stays light.

### Hard bans
- Emoji as icons
- Pure black `#000` (use a tinted near-black)
- Gray text on colored backgrounds (use a darker shade of that color)
- Nested cards
- Bounce/elastic easing; scrolljacking; animating every element
- Mixed padding, near-miss alignment, text overflow
- Filler copy: "Unleash", "Supercharge", "Seamless", "Elevate", "Empower", "Journey", "Boost your workflow"; any line a competitor could use unchanged
- Defense-marketing clichés: stencil type, camo, "mission-critical", "battle-tested"
