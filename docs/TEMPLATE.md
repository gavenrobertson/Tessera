# Site starter

A project template for building websites with Claude Code that don't look AI-generated. Use it for client work, your own products, anything with a front page. Copy this folder for each new site, then follow `docs/prompts.md` from step 0.

> **In this repo:** Tessera's project page (`site/`) was built with this kit. The kit's files (`CLAUDE.md`, `docs/`, `scripts/`, `machine-setup/`, `.claude/`) are still here and still apply to any work on the site. The page's source is in `site/`, not `src/`, so scan it with `sh scripts/slop-scan.sh site`. The library itself is described in the [README](../README.md).

"Client" in these files means whoever the site is for, including you.

---

## Contents

- [Why this exists](#why-this-exists)
- [What's in the box](#whats-in-the-box)
- [Requirements](#requirements)
- [Quick start](#quick-start)
- [One-time setup (per computer)](#one-time-setup-per-computer)
- [Per-project setup](#per-project-setup)
- [The workflow](#the-workflow)
- [The project rules (CLAUDE.md)](#the-project-rules-claudemd)
- [How the design rules work](#how-the-design-rules-work)
- [Tools reference](#tools-reference)
  - [`scripts/screenshot.mjs`](#scriptsscreenshotmjs)
  - [`scripts/slop-scan.sh`](#scriptsslop-scansh)
  - [`anti-slop-audit` skill](#anti-slop-audit-skill)
- [File-by-file reference](#file-by-file-reference)
- [Which skills do what](#which-skills-do-what)
- [Keeping AI attribution out of your history](#keeping-ai-attribution-out-of-your-history)
- [Running the scanner in CI](#running-the-scanner-in-ci)
- [Customizing the kit](#customizing-the-kit)
- [Troubleshooting](#troubleshooting)
- [FAQ](#faq)
- [Add later, only when needed](#add-later-only-when-needed)

---

## Why this exists

Left alone, a model picks the most likely option at every step: the most likely font, the most likely palette, the most likely layout. Each choice is reasonable. Together they make the page every other generated site already has.

So the problem isn't any one font or color. It's **choosing by default**. Inter, indigo or a centered hero can all be right, but only if someone chose them for a reason. The tells also change over time. In 2022–24 it was indigo gradients on Inter. In 2026 it's a cream background, an italic serif headline and a forest-green button.

This kit turns that into process:

1. **Decisions come before code.** A brief, one central idea, five directions (the safest two thrown out), real prototypes, and a locked design system, all before the first real section is built.
2. **Defaults need a written reason.** `docs/DESIGN.md` lists the usual defaults. You can use any of them, but only after writing why under *Chosen on purpose*. A scanner checks the code against that list.
3. **The render is what counts, not the code.** Every screen is screenshotted at three widths and looked at before it's called done.
4. **The builder doesn't review its own work.** Reviews run in a fresh session.
5. **You make the calls.** Claude iterates on look and feel. You approve the idea, the direction, the structure, the copy and anything the client sees.

The test for the finished site: show it to someone and say "AI made this." If they believe you right away, it isn't done.

---

## What's in the box

| Part | What it does |
|---|---|
| `CLAUDE.md` | Rules Claude Code loads in every session: what to read first, plan before code, and what "done" means for a screen. |
| `docs/` | The brief, design system, copy, references, personas, plans, checklist and the step-by-step prompts. Most are templates you fill in per project. |
| `scripts/screenshot.mjs` | Screenshots a page at 375, 768 and 1440 px and reports horizontal overflow and console errors. |
| `scripts/slop-scan.sh` | Finds code-level tells (default fonts, banned colors, filler copy) and fails with exit code 1 if it finds any. Works in CI. |
| `.claude/skills/anti-slop-audit/` | A reviewer skill that audits the rendered page against your brief and design system. |
| `.claude/settings.json` | Turns off Claude's commit and PR attribution for this project. |
| `machine-setup/` | One-time computer setup: attribution off, a global commit hook, skill installs, and a Husky helper. |

---

## Requirements

| Tool | Why | Notes |
|---|---|---|
| [Claude Code](https://code.claude.com) | Runs the workflow | CLI, desktop, web or IDE extension |
| Git | Version control, commit hook | |
| Node.js 18+ and npm | `screenshot.mjs`, skill installs | The script uses ES modules and top-level `await` |
| Playwright + Chromium | Lets Claude see the page | Installed per project, see below |
| POSIX `sh` / `bash` | `slop-scan.sh`, setup scripts | macOS, Linux, or Git Bash on Windows |
| Python 3 *or* Node | Merging into `~/.claude/settings.json` | Only for `setup-machine.sh` |

The kit doesn't pick a framework. Plain HTML/CSS/JS, Astro, Next, Eleventy and SvelteKit all work. The scripts only need a URL to screenshot and a source folder to scan (default `src/`).

---

## Quick start

```bash
bash machine-setup/setup-machine.sh --skills
```

```bash
cp -r site-starter ~/sites/<name> && cd ~/sites/<name>
```

```bash
rm -rf .git && git init
```

```bash
npm init -y && npm i -D playwright && npx playwright install chromium
```

Then open Claude Code in the new folder, run `/setup-matt-pocock-skills` once, and start step 0:

```
/grill-me I'm building a website for <client>. Interview me until you can
fill in every section of docs/brief.md and the Facts table in docs/copy.md.
```

Each step after that is a copy-paste prompt in `docs/prompts.md`.

The first command is per computer, the rest per project. `rm -rf .git` drops this template's history so the new site starts clean. Skip it if you copied the folder without `.git`.

---

## One-time setup (per computer)

```bash
bash machine-setup/setup-machine.sh --skills
```

It's safe to run more than once. Each step:

### 1. Turns off Claude attribution globally

Sets this in `~/.claude/settings.json`:

```json
"attribution": { "commit": "", "pr": "", "sessionUrl": false }
```

- Your existing settings are merged, not replaced, and backed up first to `~/.claude/settings.json.bak`.
- The old `includeCoAuthoredBy` key is removed.
- The merge uses `python3`, then `python`, then `node`, whichever it finds first. If it finds none and you already have a settings file, it prints the JSON for you to add by hand and stops.
- Start a new Claude Code session for the change to apply.

### 2. Installs a global `commit-msg` hook

Copies `machine-setup/commit-msg` into your global hooks folder and points `git config --global core.hooksPath` at it. The hook removes:

- `Co-Authored-By:` lines that mention Anthropic or Claude. Human co-authors are kept.
- Any `Generated with … Claude` line.

Details:

- If `core.hooksPath` is already set, it uses that folder. Otherwise it uses `~/.githooks`.
- If a `commit-msg` hook already exists there and isn't this one (identified by the `tessera-attribution-hook` marker, or the older `webfoot-attribution-hook`), the script leaves it alone and asks you to merge the two by hand.
- After cleaning the message, the hook runs the repo's own `.git/hooks/commit-msg` if there is one.
- **Caveat:** a global `core.hooksPath` means git stops reading each repo's `.git/hooks/` folder. Only `commit-msg` is passed along. A repo-local `pre-commit` or `pre-push` in `.git/hooks/` won't run. Hook managers like Husky set their own path per repo and aren't affected (see [Husky](#using-husky)).
- Skip this step with `--no-hook`.

### 3. Prints your git identity

Shows `user.name` and `user.email`, since that's who GitHub credits for each commit. If either says `<not set>`, set it:

```bash
git config --global user.name "Your Name"
```

```bash
git config --global user.email "you@example.com"
```

### 4. Installs the skills (only with `--skills`)

- **frontend-design** (Anthropic): baseline design taste, always on.
- **Impeccable** (Paul Bakaus): polish, typesetting, audits, and `document` to build a DESIGN.md from an existing site.
- **Matt Pocock's plugin**: `/grill-me`, `/prototype`, `/to-spec`, `/to-tickets`, `/code-review`, `/pr`, `/handoff` and more.

Leave off `--skills` if you already have them. Each install prints a fallback command if it fails.

### Options

| Flag | Effect |
|---|---|
| *(none)* | Attribution off, commit hook, print identity |
| `--skills` | Also install the skills above |
| `--no-hook` | Skip the global git hook |

### Check it worked

Make a test commit through Claude Code, then:

```bash
git log -1 --format=%B
```

There should be no `Co-Authored-By` or "Generated with Claude Code" line.

### Undo

```bash
mv ~/.claude/settings.json.bak ~/.claude/settings.json
```

```bash
git config --global --unset core.hooksPath
```

Then delete `~/.githooks/commit-msg`, or the hook in whatever folder your `core.hooksPath` pointed to.

---

## Per-project setup

### 1. Copy the kit

```bash
cp -r site-starter ~/sites/<name> && cd ~/sites/<name>
```

```bash
rm -rf .git && git init
```

### 2. Give Claude eyes

```bash
npm init -y && npm i -D playwright && npx playwright install chromium
```

If Playwright can't download its browser, point the script at an installed Chrome instead:

```bash
export CHROME_PATH="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
```

### 3. Optional `package.json` scripts

```json
"scripts": {
  "shots": "node scripts/screenshot.mjs http://localhost:3000",
  "slop": "sh scripts/slop-scan.sh src"
}
```

Change the port and source folder to match your framework. Some examples: Vite and SvelteKit use `5173`, Astro uses `4321`, Next uses `3000`. Next puts code in `app/` or `src/app/`.

### 4. Set up the engineering skills

In Claude Code, run `/setup-matt-pocock-skills` once and answer:

- **Issue tracker:** local markdown (`.scratch/`), unless the client repo lives on GitHub and you want issues there.
- **Docs location:** `docs/`.

### Using Husky

Husky (or `/setup-pre-commit`) sets its own hooks folder for the repo, which overrides the global attribution hook. Run this once inside the repo after Husky is set up:

```bash
bash machine-setup/add-to-husky.sh
```

It adds the attribution-stripping block to the top of `.husky/commit-msg`, so tools later in the hook (such as commitlint) only see the cleaned message. If the file doesn't exist, it creates it. Running it twice does nothing the second time. Commit `.husky/commit-msg` so the hook applies on every machine.

---

## The workflow

Thirteen steps, 0–12. Each one forces a decision Claude would otherwise make by default. The full copy-paste prompts are in [`docs/prompts.md`](prompts.md). 🧑 marks where you decide; Claude doesn't move past those without you.

| # | Step | You | Claude | Output |
|---|---|---|---|---|
| 0 | Grill | Answer questions | `/grill-me` interviews you and looks things up | `docs/brief.md`, Facts in `docs/copy.md` |
| 1 | Idea + signature | Pick the idea | Feature mining: one idea, a signature feature, a motif | "The one idea" + signature in the brief |
| 2 | Directions 🧑 | Drop the safest 2 | 5 directions, most to least expected | Shortlist of 2–3 |
| 3 | See them 🧑 | Pick one | `/prototype`: 3 switchable variants | Throwaway branch |
| 4 | Lock the system | — | Writes the design system | `docs/DESIGN.md` |
| 5 | v0 skeleton 🧑 | Approve (with the client) | Layout, tokens, placeholder blocks | Approved structure |
| 6 | Plan 🧑 | Approve | Plan file, or `/to-spec` + `/to-tickets` | `docs/plans/` or `.scratch/` |
| 7 | Build + visual loop | — | Build, screenshot, fix; two clean passes per section | `screenshots/`, one commit per section |
| 8 | Real copy | Confirm guessed facts | Rewrites copy in the client's voice | `docs/copy.md` |
| 9 | Review | Start a fresh session | `anti-slop-audit` + `/code-review` | Findings, then fixes |
| 10 | Push it further | — | One layout move, one type moment, one client-specific interaction | — |
| 11 | People 🧑 | Pick personas; do the "AI made this" test | Persona and accessibility reviews | `docs/personas.md` |
| 12 | Ship | Merge | `/pr` with before/after screenshots | `docs/checklist.md` |

### Why this order

- **The one idea comes before directions**, because it should drive them. Directions made without an idea are just styles.
- **Variants are judged as real pages, not paragraphs.** A direction that sounds good can look generic once it's built.
- **Structure is approved at v0, while changes are cheap.** This is the moment to show the client.
- **Copy goes in before review and personas**, because placeholder text hides the biggest problems.
- **The reviewer is never the builder.** A session that made the choices will defend them.

### Step by step

<details>
<summary><strong>0. Grill</strong>: fill in the brief</summary>

`/grill-me` interviews you until it can fill in every section of `docs/brief.md` (audience, the one action, tone, constraints, trust signals) and the Facts table in `docs/copy.md`. It looks up what it can on its own (the client's current site, their Google listing) and asks you for the decisions.

For a bigger build with its own vocabulary, such as an app or a site with many content types, use `/grill-with-docs`. It also writes a `GLOSSARY.md` and ADRs (records of why each decision was made).
</details>

<details>
<summary><strong>1. The one idea + signature feature</strong></summary>

Claude proposes three candidates for "the one idea": a single sentence, ideally a surprising or contrarian angle taken from the client's real world. For the one you pick, it:

1. Lists the 6–8 claims the site makes to a visitor.
2. Invents an interactive or animated section for each claim that lets the visitor *see* it's true: a race, a toggle, a before/after, a live counter, a map, a calendar, a demo.
3. Picks one visual motif and says how every section uses it.
4. Suggests 2–3 public-domain artworks and how to treat them in the brand color.
5. Writes the section headlines.
</details>

<details>
<summary><strong>2. Directions</strong> 🧑</summary>

With the brief, `docs/LOOK.md` and your references in hand, Claude proposes five design directions, ordered from most to least expected. Each comes with a concept, a type pairing with a reason, an oklch palette, a layout idea, and how the motif shows up. It then says which of the top two are "AI default" territory.

Throw out the safest one or two and keep a shortlist of 2–3.
</details>

<details>
<summary><strong>3. See them</strong> 🧑</summary>

`/prototype` builds the hero and first section in each shortlisted direction as switchable variants (`?variant=a`, `b`, `c`), then screenshots them side by side. Pick one, or take parts from each. The prototype goes on a side branch, never into main.

There's an optional prompt at the end of `docs/prompts.md` that does the same with three parallel subagents instead of `/prototype`.
</details>

<details>
<summary><strong>4. Lock the system</strong></summary>

Claude fills in `docs/DESIGN.md`: tokens as CSS variables, type scale, spacing scale, radius, motion, and **Defaults and bans**. Every default the chosen direction uses gets a reason under *Chosen on purpose*. The rejected directions are recorded with why. Every later screen follows this file.
</details>

<details>
<summary><strong>5. v0 skeleton</strong> 🧑</summary>

Layout, tokens and labelled placeholder blocks only. No polish and no marketing copy. Screenshotted at 375 and 1440 px so you can approve the section order and grid. The hero must not be a centered headline over a button.
</details>

<details>
<summary><strong>6. Plan</strong> 🧑</summary>

- **Small site:** `docs/plans/<page>.md` from `docs/plans/_template.md`. No code until you approve it.
- **Bigger build:** `/to-spec`, then `/to-tickets`. Each ticket is a thin slice: one section or one feature, end to end.
</details>

<details>
<summary><strong>7. Build + the visual loop</strong></summary>

One section per run:

1. Build it against the plan or ticket.
2. Run `node scripts/screenshot.mjs http://localhost:<port>` and open the PNGs.
3. List every flaw in hierarchy, spacing, alignment, contrast and overflow, judged from the render rather than the code.
4. Fix them all and screenshot again. Repeat until **two passes in a row find nothing**.
5. Run `sh scripts/slop-scan.sh src`.
6. Commit.

A commit per section gives step 9 a clean point to compare against.
</details>

<details>
<summary><strong>8. Real copy</strong></summary>

All copy is rewritten in the voice from `docs/copy.md`, using the Facts table, with specific nouns, numbers, names and places. No line that could appear on a competitor's site unchanged. Claude lists every fact it had to guess so you can confirm it with the client.
</details>

<details>
<summary><strong>9. Review</strong>: in a fresh session</summary>

Not the session that built it.

- **Visual:** `anti-slop-audit` on the running site. Then Claude names the most generic-looking section and redoes it three different ways.
- **Code:** `/code-review since <main or the commit before the build started>`. It checks the code against `CODING_STANDARDS.md` and against the plan or spec.

Paste both reports back into the build session and fix them there.
</details>

<details>
<summary><strong>10. Push it further</strong></summary>

"Clean but safe" isn't done. Add three deliberate moments: one unexpected layout move, one typographic moment, and one interaction specific to the client. Keep everything else quiet so those three stand out. Run the visual loop again afterwards.
</details>

<details>
<summary><strong>11. People</strong> 🧑</summary>

Claude reviews the rendered site as three personas from `docs/personas.md`, one at a time, keeping what it observed separate from what it assumed. Then run `design:accessibility-review` (or `/impeccable audit`). Also show the site to a real person and do the "AI made this" test.
</details>

<details>
<summary><strong>12. Ship</strong></summary>

Work through `docs/checklist.md`, then run `/pr` using the 375 and 1440 px screenshots as before/after evidence.
</details>

### Shortcuts

- **Small site (1–3 pages, a week or less):** skip `/to-spec` and `/to-tickets` and use the plan template. Run `/prototype` with 2 variants. Keep every other step.
- **Long build:** when a session gets long, run `/handoff` and continue in a fresh one.

---

## The project rules (CLAUDE.md)

Claude Code loads `CLAUDE.md` into every session in this folder. In short:

**Read before any UI work, in this order:** `docs/brief.md`, `docs/DESIGN.md`, `docs/copy.md`, `CODING_STANDARDS.md`, `docs/LOOK.md`.

**Stop if the foundations are empty.** If `brief.md` or `DESIGN.md` still has `<placeholders>`, Claude goes back to the first unfinished step in `docs/prompts.md` instead of inventing a brief or design system on the spot.

**How work happens:**
- Plan first: a plan file or spec, approved before code.
- One section or feature at a time.
- v0 before polish.
- Colors, spacing, radius and fonts come only from the tokens.

**Definition of done for any screen:**
1. Screenshotted at 375, 768 and 1440 px, and the PNGs were looked at.
2. Every flaw found is fixed, and a fresh pass finds nothing new.
3. `slop-scan.sh` is clean, or each remaining hit is justified in DESIGN.md.
4. Checked by eye against Defaults and bans (the scanner can't see layout).
5. `prefers-reduced-motion` respected, keyboard focus visible, text contrast at least WCAG AA.

**Review** runs in a fresh session. **Attribution** never appears in commits, PRs, comments or files.

`CLAUDE.md` is kept short on purpose. Taste goes in `docs/DESIGN.md` and reusable process goes in `.claude/skills/`.

---

## How the design rules work

`docs/DESIGN.md` sorts the usual tells into two tiers.

### Defaults: allowed, but only on purpose

Any of these can be the right call. None of them may be used *because it's the default*.

| Area | Defaults |
|---|---|
| Type | Inter, Roboto or Geist as the only typeface; italic serif display headline |
| Color | Cream + serif + forest/sage green (any two); indigo/violet primaries; gradients and gradient text; glow on dark; pure white |
| Components | Stock shadcn/Tailwind cards; large uniform rounding; pill buttons; centered hero + 3 cards + CTA; an icon above every heading |
| Motion | Fade-up on every section; scale on hover |

To use one, add a line under **Chosen on purpose** saying why it fits this brief better than the alternatives you considered:

```markdown
### Chosen on purpose
- White page background: the product screenshots supply the color; everything
  else stays quiet. Text is tinted near-black, borders tinted gray.
- Inter for body and UI: a dense data tool, and Inter's tabular figures hold up
  at 13 px. Display is Söhne Breit.
```

No line, no use. "It's clean" or "it's modern" isn't a reason, and the audit will reject it.

### Hard bans: almost never right

Emoji as icons · pure `#000` · gray text on colored backgrounds · nested cards · bounce or elastic easing · scrolljacking · animating every element · mixed padding, near-miss alignment, text overflow · filler copy (the list is in `docs/copy.md`).

### Fine when they fit

Mesh or aurora backgrounds, bento grids and glassmorphism aren't tells on their own.

### What to do instead

`docs/LOOK.md` explains each tell and the move that replaces it: one idea that drives everything, proof instead of claims, one repeated motif, typography doing the heavy lifting, color sampled from the client's real world, real imagery (never stock), asymmetric layout, restrained motion, specific copy, and one moment of delight.

---

## Tools reference

### `scripts/screenshot.mjs`

Screenshots a page at several widths so the render can be reviewed, and flags common problems.

```bash
node scripts/screenshot.mjs <url> [name]
```

| Example | Result |
|---|---|
| `node scripts/screenshot.mjs http://localhost:3000` | `screenshots/home-375.png`, `home-768.png`, `home-1440.png` |
| `node scripts/screenshot.mjs http://localhost:3000/about` | `screenshots/about-*.png` |
| `node scripts/screenshot.mjs http://localhost:3000/about/team` | `screenshots/about-team-*.png` |
| `node scripts/screenshot.mjs "http://localhost:5173/?variant=b" variant-b` | `screenshots/variant-b-*.png` |

**Name:** the second argument if given. Otherwise it comes from the URL path, with non-alphanumeric runs turned into `-`, and `/` becomes `home`. The query string is ignored, so pass a name when you compare variants or they overwrite each other.

**Environment variables:**

| Variable | Default | Effect |
|---|---|---|
| `WIDTHS` | `375,768,1440` | Comma-separated viewport widths |
| `CHROME_PATH` | — | Use an installed Chrome instead of Playwright's Chromium |
| `REDUCED_MOTION` | unset | Any value emulates `prefers-reduced-motion: reduce` |

**What it does at each width:**
1. Opens the page with a viewport height of 812 (375 px), 1024 (768 px) or 900 (1440 px and any other width). Widths up to 768 px render at 2× pixel density.
2. Waits for the network to go idle.
3. Scrolls through the page in viewport-height steps to trigger lazy images and scroll reveals, then back to the top, and waits 800 ms for the load reveal to finish.
4. Looks for **horizontal overflow**: any element whose right edge goes past the viewport, reporting up to five as `tag#id.class (right edge Npx)`.
5. Saves a **full-page** PNG to `screenshots/`, which is in `.gitignore`.

It also collects **console errors** and **uncaught page errors** and prints everything it found at the end.

> **Note:** the script exits `0` even when it reports overflow or errors. It's a tool for looking, not a gate. Read its output, then open the PNGs.

### `scripts/slop-scan.sh`

Greps source files for code-level tells. It reads `docs/DESIGN.md` to tell a deliberate default from an unchosen one.

```bash
sh scripts/slop-scan.sh [folder]
```

The folder defaults to `src`.

**Exit codes:** `0` clean · `1` something flagged · `2` folder not found.

**Example output:**

```
== [DEFAULT, no reason in DESIGN.md] Inter (1)
src/index.html:1:<style>body{font-family: Inter, sans-serif;color:#000}

== [BAN] Pure black (1)
src/index.html:1:<style>body{font-family: Inter, sans-serif;color:#000}

== [BAN] Filler copy (1)
src/index.html:3:<p>...</p>

slop-scan: 3 flagged in src. Fix them, or for a default you mean to use, add
the reason under 'Chosen on purpose' in docs/DESIGN.md.
```

When a default is justified, it's listed under "Defaults in use, with a reason in DESIGN.md" instead of being flagged.

**What it checks:**

| Tier | Check | Catches | Unlocked by a Chosen on purpose line mentioning… |
|---|---|---|---|
| Default | Inter / Roboto / Geist | `font-family: Inter`, `family=Inter` (Google Fonts), `geist/font` | the font's name |
| Default | Indigo / violet / purple | `indigo-500`-style classes, common indigo/violet hexes | `indigo`, `violet` or `purple` |
| Default | Gradient text | `bg-clip-text`, `background-clip: text`, transparent text fill | `gradient` |
| Default | Gradient fills | `bg-gradient-to-*`, `linear-gradient(`, `radial-gradient(` | `gradient` |
| Default | Cream background | Common cream hexes, `bg-stone-50`, `bg-amber-50` | `cream` |
| Default | Stock shadcn card | `rounded-lg border bg-card shadow-sm` | `shadcn` |
| Default | Large rounding / pills | `rounded-2xl`, `rounded-3xl`, `rounded-full` | `round` or `pill` |
| Default | Scale on hover | `hover:scale-*`, `:hover { transform: scale… }` | `scale` |
| Default | Pure white | `#fff`, `#ffffff`, `bg-white`, `text-white`, `rgb(255,255,255)`, `: white` | `white` or `#fff` |
| Default | Glow shadow | Colored Tailwind shadows, `box-shadow: … 0 0 NNpx` | `glow` |
| Ban | Pure black | `#000`, `#000000`, `bg-black`, `text-black`, `rgb(0,0,0)` | — |
| Ban | Bounce / elastic | `animate-bounce`, `ease-bounce`, `easeOutBack`, `cubic-bezier` with a negative value | — |
| Ban | Emoji | A set of common "icon" emoji | — |
| Ban | Filler copy | The banned phrases from `docs/copy.md` | — |

**How unlocking works:** the scanner reads the text under `### Chosen on purpose` in DESIGN.md, skipping the template's `<placeholder>` lines, and looks for the keyword. It's a keyword match, so it can't judge whether your reason is any good. That's the job of the review in step 9.

**Exceptions for one line:** add a comment containing `slop-ok` to that line and it's skipped. Use it for real one-offs, like a third-party embed you can't change.

**Other details:**
- **Scanned:** `.html .htm .css .scss .js .jsx .ts .tsx .vue .svelte .astro .md .mdx .njk .liquid .php`
- **Skipped:** `node_modules`, `dist`, `build`, `.next`, `.astro`, `.git`
- **Another design file:** set `DESIGN_FILE=path/to/DESIGN.md`.
- At most 15 hits are shown per check, followed by a count of the rest.
- It doesn't scan `docs/`. Those files name the tells on purpose, so they'd all be flagged.

**What it can't see:** layout. A centered hero over three cards, weak hierarchy, cramped spacing and overflow only show in the render. That's what the screenshot loop and the audit are for.

### `anti-slop-audit` skill

Lives in `.claude/skills/anti-slop-audit/SKILL.md`. Run it in a **fresh session**, not the one that built the page:

```
Use the anti-slop-audit skill on http://localhost:<port>.
```

It:
1. Reads the brief, DESIGN.md (especially Defaults and bans and Chosen on purpose), LOOK.md and copy.md.
2. Takes screenshots and bases its visual findings on the PNGs. If it can't take them, it marks every visual finding "from code only".
3. Runs `slop-scan.sh` and checks each hit by hand.
4. Goes through 14 tells and marks each one **absent**, **present: chosen on purpose** or **present: default**, with evidence. It judges the written reasons too.
5. Checks the positive moves: a palette from the client's world, real imagery, typography doing the work, one idea, a signature feature only this client could have, a repeated motif.
6. Answers the glance test honestly.

Its report has four parts: **Verdict**, **Findings** (a table, most severe first, with screenshot or `file:line` evidence and a fix), **Most generic section** (with three redesigns), and **What's working**. It doesn't fix anything. You take the report back to the build session.

---

## File-by-file reference

```
.
├── CLAUDE.md                       Project rules loaded into every Claude Code session
├── CODING_STANDARDS.md             How code uses the tokens; read by /code-review
├── README.md                       The project's README (this guide is docs/TEMPLATE.md)
├── .gitignore                      node_modules/, screenshots/, .DS_Store
├── .claude/
│   ├── settings.json               Attribution off for this project
│   └── skills/
│       └── anti-slop-audit/
│           └── SKILL.md            Visual reviewer skill (run in a fresh session)
├── docs/
│   ├── brief.md                    TEMPLATE: audience, one action, tone, the one idea, constraints
│   ├── DESIGN.md                   TEMPLATE: tokens, type, layout, motion, Defaults and bans
│   ├── copy.md                     TEMPLATE: voice, banned phrases, Facts table, page copy, microcopy
│   ├── LOOK.md                     The AI tells, ranked, and what to do instead
│   ├── prompts.md                  The 13 steps with copy-paste prompts
│   ├── personas.md                 Critique personas: rewrite three per project
│   ├── checklist.md                Per-client ship checklist
│   ├── references/
│   │   └── README.md               TEMPLATE: drop photos here, one line each on what to take
│   └── plans/
│       └── _template.md            Plan-before-code template
├── scripts/
│   ├── screenshot.mjs              375 / 768 / 1440 px screenshots + overflow and console checks
│   └── slop-scan.sh                Code-level tell scanner; exit 1 for CI
└── machine-setup/
    ├── setup-machine.sh            One-time computer setup
    ├── claude-settings.json        The attribution block, for adding by hand
    ├── commit-msg                  Global hook that strips AI attribution
    └── add-to-husky.sh             Adds the same stripping to a Husky repo
```

### The docs you fill in

| File | Filled in at | Contains |
|---|---|---|
| `docs/brief.md` | Step 0, updated in step 1 | Primary and secondary visitors · the one action (one tap on mobile) · supporting actions · tone in three words, and what it isn't · the one idea · references · constraints (content, brand assets, hosting, budget, must-keeps) · trust signals · signature feature |
| `docs/copy.md` | Step 0 (Facts), step 8 (copy) | Voice · banned phrases · Facts table with a source for each fact · page copy · microcopy (form success and error, 404, empty states) |
| `docs/references/` | Before step 2 | Photos or screenshots from the client's world, and what to take from each: a quality, not a layout |
| `docs/DESIGN.md` | Step 4 | Direction and rejected directions · tokens · type · layout · color · motion · signature · Defaults and bans with Chosen on purpose |
| `docs/plans/<feature>.md` | Step 6 | Goal · approach · files touched · risks · done-when checklist |
| `docs/personas.md` | Step 11 | Three personas rewritten for the real audience |

### The docs you read

| File | When |
|---|---|
| `docs/LOOK.md` | Before the kickoff, the bolder pass, and every review |
| `docs/prompts.md` | At every step |
| `docs/checklist.md` | Throughout, and before shipping |
| `CODING_STANDARDS.md` | While building, and during `/code-review` |

### What `CODING_STANDARDS.md` covers

- **Tokens:** no raw hex/rgb/oklch in components, no spacing off the scale. New tokens go into DESIGN.md first, with a reason.
- **HTML:** semantic elements first, one `h1`, no skipped heading levels, real `alt` text, `width` and `height` on images, visible labels, `tel:` links, addresses that link to maps.
- **CSS:** mobile first, no fixed widths that overflow at 375 px, `:focus-visible` everywhere, motion inside `prefers-reduced-motion: no-preference`, hover changes color or underline, never scale.
- **JavaScript:** the page works without JS. Time-based elements use the owner's time zone. No dependency for something a few lines can do.
- **Content:** copy from `copy.md`, no lorem ipsum, no stock images.
- **Git:** small commits, one section each, no AI attribution.

---

## Which skills do what

| Skill | Source | Used at |
|---|---|---|
| frontend-design | Anthropic | Always on: baseline taste |
| Impeccable (`/impeccable …`) | Paul Bakaus | Polish, typeset, audit. `document` makes a DESIGN.md from an existing site |
| `/grill-me`, `/grill-with-docs` | Matt Pocock | Step 0 |
| `/prototype` | Matt Pocock | Step 3 |
| `/to-spec`, `/to-tickets` | Matt Pocock | Step 6 (bigger builds) |
| `/code-review` | Matt Pocock | Step 9 |
| `/pr`, `/handoff` | Matt Pocock | Step 12; long sessions |
| `anti-slop-audit` | this kit | Step 9 |
| `design:accessibility-review` | Claude design plugin | Step 11 |

Pocock's plugin also brings `/tdd` and `/diagnosing-bugs`, which are worth using on your non-web projects. You can ignore `triage`, `wayfinder` and the rest for most website work. If you'd rather not load them at all, install with `npx skills@latest add mattpocock/skills` and pick only the skills above.

Don't stack more design skills on top. Competing design systems are their own tell, and each skill costs tokens.

---

## Keeping AI attribution out of your history

There are three layers, so one failing doesn't leak:

| Layer | Where | Covers |
|---|---|---|
| Claude settings | `~/.claude/settings.json` (global) and `.claude/settings.json` (this project) | Claude Code doesn't add the trailers or PR footer in the first place |
| Global git hook | `core.hooksPath` → `commit-msg` | Strips them from any commit, whatever wrote the message |
| Husky hook | `.husky/commit-msg` via `add-to-husky.sh` | Repos where Husky overrides the global hook |

Check a repo before shipping:

```bash
git log --format=%B | grep -i -E "co-authored|generated with"
```

It should print nothing.

---

## Running the scanner in CI

`slop-scan.sh` exits `1` on any hit, so it can block a deploy. For GitHub Actions, add `.github/workflows/slop-scan.yml`:

```yaml
name: slop-scan
on: [push, pull_request]
jobs:
  scan:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      - run: sh scripts/slop-scan.sh src
```

On other CI, or as a deploy step, run `sh scripts/slop-scan.sh src` before the build.

---

## Customizing the kit

- **New tells.** The fingerprint moves. When you spot a new default, add it to DESIGN.md (Defaults, or Hard bans), explain it in LOOK.md, and if it shows up in code, add a `default` or `ban` line to `slop-scan.sh`:

  ```sh
  # default <label> <grep -E pattern> <grep flags> <keyword regex for Chosen on purpose>
  default "Space Grotesk" "font-family:[[:space:]]*[\"']?Space Grotesk" "-i" 'space grotesk'

  # ban <label> <grep -E pattern> <grep flags>
  ban "Marquee" '<marquee' "-i"
  ```

- **Banned phrases.** Edit the list in `docs/copy.md` and the `Filler copy` pattern in `slop-scan.sh` together.
- **Breakpoints.** Use the `WIDTHS` variable for one run, or change the default in `screenshot.mjs`, plus the "Definition of done" in `CLAUDE.md`, `CODING_STANDARDS.md` and the plan template.
- **Personas.** Rewrite three per project to match the real audience in the brief.
- **Your own version.** Improvements you make in one project belong back in your copy of this kit, so the next site starts with them.

Keep `CLAUDE.md` short. Don't turn a one-off fix into a permanent rule there.

---

## Troubleshooting

**`Cannot find package 'playwright'`**
Playwright isn't installed in this project. Run `npm i -D playwright` in the project root.

**`Executable doesn't exist` / browser download fails**
Run `npx playwright install chromium`. If that's blocked (corporate network, unsupported OS), set `CHROME_PATH` to an installed Chrome or Chromium.

**`slop-scan: folder 'src' not found` (exit 2)**
Your framework keeps its code somewhere else. Pass the folder: `sh scripts/slop-scan.sh app`, or `.` for a flat static site. Watch out with `.`: scanning the repo root also scans `docs/` and `README.md`, which name the tells on purpose and will be flagged.

**A default is still flagged after I wrote a reason**
Check three things. The line is under the `### Chosen on purpose` heading, before the next heading. It doesn't start with `<` (template placeholder lines are skipped). And it contains the keyword the check looks for (see the table under [`scripts/slop-scan.sh`](#scriptsslop-scansh)).

**Screenshots show half-loaded content or missing reveal animations**
The script waits for network idle plus 800 ms. For slower reveals, make sure content shows without JS (a coding standard anyway), or check the static state with `REDUCED_MOTION=1`.

**Variant screenshots overwrite each other**
The query string isn't part of the name. Pass a name: `node scripts/screenshot.mjs "<url>?variant=b" variant-b`.

**Attribution lines still show up in commits**
- Start a new Claude Code session after changing settings.
- Run `git config --global core.hooksPath` and check the folder has an executable `commit-msg`.
- If the repo uses Husky, run `machine-setup/add-to-husky.sh`.
- If the setup script said your existing `commit-msg` "isn't ours", merge `machine-setup/commit-msg` into it by hand.

**A repo's local hooks stopped running**
That comes from the global `core.hooksPath` (see [step 2](#2-installs-a-global-commit-msg-hook)). Either move that repo to a hook manager like Husky and run `add-to-husky.sh`, or rerun the setup with `--no-hook` and unset `core.hooksPath`.

**Claude starts designing before the brief is done**
`CLAUDE.md` tells it to stop when `brief.md` or `DESIGN.md` still has `<placeholders>`. Remind it, or start the session with step 0 from `docs/prompts.md`.

---

## FAQ

**Is this only for client work?**
No. "Client" means whoever the site is for, including you.

**Can I use Inter / a cream background / a centered hero?**
Yes, if you write down why it's right for this brief under *Chosen on purpose*. The kit bans reflexes, not fonts.

**Does it pick a framework?**
No. The scripts only need a URL and a source folder. The good examples in `docs/LOOK.md` are plain HTML/CSS/JS or a small framework, a few `<canvas>` effects and inline SVG.

**Why must reviews happen in a fresh session?**
A session that made the choices defends them. A fresh one only sees the render and the rules.

**Isn't 13 steps a lot for a small site?**
Use the small-site path: the plan template instead of specs and tickets, and two prototype variants instead of three. The steps that remain are the ones that stop the page from looking like everyone else's.

**What's the "AI made this" test?**
Show the finished site to a real person and say "AI made this." If they believe you right away, it isn't done.

---

## Add later, only when needed

- **Autonomous screenshot loops:** the design-loop or ui-loop plugins.
- **Playwright MCP**, if you'd rather Claude drive the browser directly than run `screenshot.mjs`.
- **CI:** run `sh scripts/slop-scan.sh src` before every deploy ([example](#running-the-scanner-in-ci)).
