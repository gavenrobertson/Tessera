# The workflow, prompt by prompt

Fill in the `<angle brackets>`. Each step forces a decision Claude would otherwise make by default. Steps marked 🧑 are where you decide; Claude doesn't move past them without you.

| # | Step | Tool | Output |
|---|---|---|---|
| 0 | Grill | `/grill-me` | `docs/brief.md`, Facts in `docs/copy.md` |
| 1 | Idea + signature feature | Feature mining prompt | "The one idea" + signature in brief |
| 2 | Directions 🧑 | Kickoff prompt | 5 directions, safest 2 dropped |
| 3 | See them 🧑 | `/prototype` (UI) | 3 switchable variants, pick one |
| 4 | Lock the system | Lock prompt | `docs/DESIGN.md` |
| 5 | v0 skeleton 🧑 | v0 prompt | Structure approved (show the client) |
| 6 | Plan 🧑 | Plan template, or `/to-spec` + `/to-tickets` | `docs/plans/` or `.scratch/` |
| 7 | Build + visual loop | Build prompt | Sections that pass 2 clean screenshot passes |
| 8 | Real copy | Copy prompt | No placeholder text anywhere |
| 9 | Review (fresh session) | `anti-slop-audit` + `/code-review` | Findings list → fixes |
| 10 | Push it further | Bolder prompt | 3 deliberate moments |
| 11 | People 🧑 | Persona prompt + `design:accessibility-review` | Fixes |
| 12 | Ship | `docs/checklist.md`, `/pr` | PR with before/after screenshots |

**Why this order:** the one idea comes *before* directions, because it should drive them. Variants are judged as real pages, not paragraphs. Copy goes in *before* review and personas, because placeholder text hides the biggest problems. The reviewer is never the builder.

**Small site (1–3 pages, a week or less)?** Skip `/to-spec` and `/to-tickets` and use `docs/plans/_template.md`. Run `/prototype` with 2 variants. Keep everything else.

**Long build?** When a session gets long, run `/handoff` and continue in a fresh session.

---

## 0. Grill (fills the brief)
```
/grill-me I'm building a website for <client>. Interview me until you can
fill in every section of docs/brief.md and the Facts table in docs/copy.md.
Look up anything you can find yourself (their current site, Google listing).
Ask me the decisions. Then write both files.
```
Use `/grill-with-docs` instead on a bigger build with its own vocabulary, e.g. an app or a site with many content types. It also writes a `GLOSSARY.md` and ADRs (records of why each decision was made).

## 1. The one idea + signature feature (feature mining)
```
Read docs/brief.md. Product: <what it is>. Propose 3 candidates for "the
one idea": a single sentence, ideally a contrarian or surprising angle,
taken from the subject's real world. For the one I pick:
1. List the 6-8 claims this site makes to a visitor.
2. For each claim, invent an interactive or animated section that lets the
   visitor SEE it's true without reading a paragraph (a race, a toggle,
   a before/after, a live counter, a terminal, a map, a calendar, a demo).
   Give each one a name, what the user does, and what changes on screen.
3. Pick ONE visual motif (dots, pixels, paper, blueprint lines, stamps...)
   and say how every section, the illustrations and one display font use it.
4. Pick 2-3 public-domain artworks (e.g. The Met's Open Access/CC0) or
   historical photos that fit, and say how to treat them (dither,
   halftone, duotone) in the brand color.
5. Write the section headlines: short, opinionated, specific numbers.
Update "The one idea" and "Signature feature" in docs/brief.md.
```
"Proof" can be as simple as a live counter, a before/after slider, a working demo or an interactive map.

## 2. Kickoff: directions 🧑
```
Read docs/brief.md, docs/LOOK.md and docs/references/README.md. Reference I like:
<url/photo> - specifically its <type / grid / color / texture>.

Before any code, propose 5 design directions ordered from MOST expected to
LEAST expected. Each must serve the one idea and the signature feature in
the brief. For each: a one-line concept, type pairing (with reason),
palette (oklch), layout idea, and how the motif shows up.
Then tell me which of the top two are "AI default" territory and why.
```
→ Throw out the safest one or two. Shortlist 2–3.

## 3. See them: prototype 🧑
```
/prototype Build the homepage hero and first section as <3> radically
different UI variants, one per shortlisted direction: <A>, <B>, <C>. Use
each direction's fonts and palette. No card grids, no centered hero over a
button. Then run `node scripts/screenshot.mjs "http://localhost:<port>/?variant=a"`
for each variant and show me the screenshots side by side.
```
→ Pick one, or take parts from each. The prototype is throwaway: it goes on a side branch, not into main.

## 4. Lock the system
```
Go with direction <N>, but <tweak>. Fill in docs/DESIGN.md with tokens as
CSS variables, type scale, spacing scale, radius rules, motion rules, and
fill in Defaults and bans: for any default this direction uses (e.g. Inter,
a centered hero), write the reason under Chosen on purpose; otherwise
don't use it. Record the rejected directions and why. Every
later screen must follow this file.
```

## 5. v0 skeleton 🧑
```
Build a v0 of the homepage: layout, tokens and placeholder blocks only, no
polish and no marketing copy. Show me the section order and grid so I can
approve the structure before you fill it in. The hero must NOT be a
centered headline over a button. Screenshot it at 375 and 1440 px.
```
→ Approve the structure here, while changes are cheap. This is the moment to show the client.

## 6. Plan 🧑
Small site:
```
Write docs/plans/<page>.md from docs/plans/_template.md for <page/feature>.
Don't write code until I approve it.
```
Bigger build (needs `/setup-matt-pocock-skills` run once; pick local markdown):
```
/to-spec
```
then
```
/to-tickets
```
Each ticket is a thin slice: one section or one feature, end to end.

## 7. Build plus the visual loop
```
Build <section / ticket> per <plan or ticket>. Then run
`node scripts/screenshot.mjs http://localhost:<port>` and open the PNGs.
Look at the render, not the code, and list every flaw in hierarchy,
spacing, alignment, contrast and overflow. Fix all of them, screenshot
again, and repeat until two passes find nothing. Then run
`sh scripts/slop-scan.sh src`. Commit when clean.
```
One section per run. Commit after each one, so step 9 has a clean point to compare against.

## 8. Copy pass
```
Rewrite all copy in the voice from docs/copy.md, using the Facts table.
Use specific nouns, numbers, names and places. No "elevate, seamless,
unleash, supercharge, journey, empower". No line that could appear on a
competitor's site unchanged. List every fact you had to guess, so I can
confirm it with the client.
```

## 9. Review (fresh session, not the one that built it)
Visual:
```
Use the anti-slop-audit skill on http://localhost:<port>. Then name the
single most generic-looking section and redo it three different ways.
```
Code:
```
/code-review since <main or the commit before the build started>
```
`/code-review` checks the code against `CODING_STANDARDS.md`, which points at DESIGN.md's tokens, and against the plan or spec. Paste both reports into the build session and fix them there.

## 10. Push it further
```
Re-read docs/LOOK.md. This is clean but safe. Make it bolder without breaking the system: one
unexpected layout move, one typographic moment, and one interaction that's
specific to <client>. Keep everything else quiet so those three stand out.
Run the visual loop again afterwards.
```

## 11. People 🧑
```
Review the rendered site as each of these people, one at a time (see
docs/personas.md): <persona 1>, <persona 2>, <persona 3>. For each: what
they look for first, where they hesitate, what they'd tap, what feels
off-brand. Separate what you observed in the render from what you're
assuming.
```
Then run the `design:accessibility-review` skill (or `/impeccable audit`). Also show the site to a real person and do the "AI made this" test.

## 12. Ship
Go through `docs/checklist.md`, then:
```
/pr  Use the 375 and 1440 px screenshots as the before/after evidence.
```

---

## Optional: parallel directions without /prototype
```
Spawn 3 subagents. Each builds the same hero in a different direction from
the kickoff (<A>, <B>, <C>). Screenshot each at 1440 and 375 px and put
them side by side. Don't blend them. I'll pick one and we delete the others.
```
