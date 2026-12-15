# How the site should look (and not look)

The Defaults and Hard bans in `DESIGN.md` say what to watch for. This file explains why, and what to do instead. Read it before the kickoff, the bolder pass and every review.

## The rule behind every rule
AI design looks generic because, with nothing else to go on, the model picks the most likely choice every time. So the problem is **choosing by default**, not any particular font or color. Inter, indigo or a centered hero can all be the right call; picking them because they're what comes out first is the tell. The fingerprint moves: in 2022–24 it was indigo and purple gradients with Inter. In 2026 it's a cream background, an italic serif headline and a forest-green button. When a choice feels obvious, ask: "is this what every other site in this category would do?" If yes, it needs a reason from the brief, written under **Chosen on purpose** in DESIGN.md, or it goes.

**The test:** show the page to someone and say "AI made this." If they believe you right away, it isn't done.

## The tells, ranked by how often real people complain
Most of these are defaults, not crimes: what gives a site away is several of them together, unchosen. The hard bans in DESIGN.md are the few that are almost never right.
1. **The "tasteful default":** cream background, serif display, forest/sage green. Any two together is a giveaway. It's most dangerous wherever it *feels* appropriate, because that's exactly when it goes unquestioned.
2. **Untouched component libraries:** every card `rounded-lg border shadow-sm`, slate grays never changed.
3. **AI purple:** indigo/violet buttons, hue around 255–280.
4. **Gradient text, gradients everywhere.**
5. **Animation spam:** every card scales on hover, every section fades up, scrolljacking.
6. **Uniform rounding:** `rounded-2xl` on everything, pill buttons by default.
7. **Neon glow** on dark backgrounds.
8. **Emoji as icons**, or a big rounded icon above every heading.
9. **Default fonts:** Inter, Geist or Roboto as the only typeface, by reflex. Each is a good typeface when chosen for a reason (dense UI, tabular figures, a neutral body under a characterful display face).
10. **The skeleton:** centered hero, three feature cards, CTA band. This shows even before any styling.
11. **Sloppiness:** mixed padding, near-miss alignment, weak hierarchy, text overflowing on mobile.
12. **Copy that says nothing:** "Unleash," "Seamless," polished lines a competitor could use unchanged.

Also: pure `#000`, gray text on colored backgrounds, nested cards, bounce/elastic easing.

**White is fine, within reason.** A white page or white text on a dark or accent fill is often the right call. What reads as unconsidered is untinted white *everywhere*: white cards on a white page with flat gray borders, and pure black text. Pair white with tinted neutrals (near-black text, warm or cool grays from the brand hue), and say in DESIGN.md where it's used.

**Not tells on their own:** mesh/aurora backgrounds, bento grids and glassmorphism are fine if they fit the brand.

## What to do instead

### One idea runs everything
Pick one sentence (from the brief) and derive everything from it: the headline, the art, the features, even the FAQ title. A tasteful page with no idea behind it still reads as a template.

### Prove claims instead of making them
For every claim the site makes, ask: "how could a visitor *see* this is true?" That's where the signature features come from: a before/after slider, a live counter or countdown, a map, a calendar, a working demo, a calculator. Paragraphs of claims look generated; things you can touch don't.

### One repeated motif
Choose one visual idea (dots, paper grain, stamps, blueprint lines, brick coursing) and repeat it in the art, one display moment, dividers and labels. Repetition is what makes a site feel designed instead of assembled.

### Typography does the heavy lifting
- Pair a display face with a body face, each chosen for a stated reason. A common face is fine if the reason is real; "it's the default" isn't a reason.
- Make the scale jump big (3x or more from hero to body) and the weights contrast hard (300 vs 800).
- One oversized, well-set line beats a stock photo with a gradient.
- Small mono "system" labels (`[ benchmark ]`, `■ LIVE`, timestamps, units) make a page feel like a real instrument.

### Color from the real world
- Sample the palette from the subject's real world: a place, an object, a material, an existing brand asset, a photo. Use it as the reference, not a palette generator.
- One accent, used sparingly. Neutrals tinted toward the brand hue. Build ramps in oklch.
- Text on a colored background is a darker shade of that color, never gray.

### Real imagery, never stock
- The owner's own photos, screenshots and work first. If the product can be shown, show the real thing.
- Fill the gaps with public-domain art (The Met Open Access / CC0) or historical photos of the town, treated in the brand color (duotone, halftone or dither), each with a small credit caption.
- Hand-drawn or scanned marks, real diagrams, or an illustrated map add texture no template has.

### Layout with intent
- Asymmetric grids, varied section rhythm. Not every section is full-width-centered.
- Don't wrap everything in cards. Use space, rules and type to separate things.
- Square or near-square corners by default; rounding is a decision, not a reflex.
- The first screen on mobile makes the primary action from the brief reachable in one tap.

### Motion with restraint
- One orchestrated page-load reveal, not scattered micro-animations.
- Hover changes color or underline, never scale.
- `prefers-reduced-motion` respected.

### Specific, slightly contrarian copy
- Real numbers, names and places: "3m 04s," "410 of 1,000," "since 1999," a named person instead of "our team."
- An opinion is fine. "Turtle came last" beats "the best solution for every need."
- If a line could appear on a competitor's site unchanged, rewrite it.

### One moment of delight
A custom hover in the brand language, a playful 404, an easter egg. Exactly one or two, tied to the client.

## Sites that get it right (from the playbook teardown)
- **turtle:** "slow and steady merges the race." A scroll-driven timeline, a benchmark race the product loses on purpose, a dithered Hokusai print.
- **nodeny:** a struck-through refusal above "Sure, here's how." A live side-by-side chat, a 1,000-dot grid of refusals, halftone classical art in electric blue.
- **absolute:** "servers that never learn your name." A SQL terminal returning `(0 rows)`, a dotted world map, a dot-matrix display font.

What they share: one concept, proof instead of promises, one repeated motif, credited public-domain art, mono system labels, and specific, contrarian copy with real numbers. They're also built simply: plain HTML/CSS/JS or a small framework, a few `<canvas>` effects and inline SVG.
