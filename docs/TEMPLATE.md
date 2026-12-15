# Site starter

A project template for websites that don't look AI-generated: client work, your own products, anything. Copy this folder for each new site, then follow `docs/prompts.md` from step 0. "Client" in these files means whoever the site is for, including you.

## One-time setup (per computer)
```bash
bash machine-setup/setup-machine.sh --skills
```
This does four things:
- Turns off Claude attribution in `~/.claude/settings.json`.
- Installs a global git hook that strips `Co-Authored-By` and "Generated with Claude Code" lines.
- Installs the design skills: frontend-design and Impeccable.
- Installs the engineering skills: Matt Pocock's plugin, for `/grill-me`, `/prototype`, `/to-spec`, `/code-review`, `/pr` and `/handoff`.

Run it without `--skills` if you already have them.

## Per-project setup
```bash
cp -r site-starter ~/sites/<name> && cd ~/sites/<name>
git init
npm init -y && npm i -D playwright && npx playwright install chromium   # gives Claude eyes
```
Then, in Claude Code, run `/setup-matt-pocock-skills` once and answer it like this:
- **Issue tracker:** local markdown (`.scratch/`), unless the client repo lives on GitHub and you want issues there.
- **Docs location:** `docs/`.

Optional `package.json` scripts:
```json
"scripts": {
  "shots": "node scripts/screenshot.mjs http://localhost:3000",
  "slop": "sh scripts/slop-scan.sh src"
}
```
If Playwright can't download its browser, point the script at Chrome: `CHROME_PATH="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"`.

**Using Husky** (or running `/setup-pre-commit`)? Husky replaces the global hook for that repo, so run this once inside the repo:
```bash
bash machine-setup/add-to-husky.sh
```

## The loop
| # | You | Claude | Where |
|---|---|---|---|
| 0 | Answer questions | `/grill-me` → writes the brief and facts | `docs/brief.md`, `docs/copy.md` |
| 1 | Pick the idea | Feature mining → one idea, signature feature, motif | brief |
| 2 | Drop the safe 2 | 5 directions, most → least expected | — |
| 3 | Pick one | `/prototype` → 3 switchable variants | throwaway branch |
| 4 | — | Writes the design system | `docs/DESIGN.md` |
| 5 | Approve (+ client) | v0 skeleton | — |
| 6 | Approve | Plan, or `/to-spec` + `/to-tickets` | `docs/plans/`, `.scratch/` |
| 7 | — | Build → screenshot → fix, two clean passes per section | `screenshots/` |
| 8 | Confirm guessed facts | Real copy | `docs/copy.md` |
| 9 | Start a fresh session | `anti-slop-audit` + `/code-review` | — |
| 10 | — | Bolder pass | — |
| 11 | Pick personas; do the "AI made this" test | Persona + accessibility review | `docs/personas.md` |
| 12 | Merge | `/pr` with before/after screenshots | `docs/checklist.md` |

You approve the idea, direction, structure, copy and anything the client sees. Claude iterates on look and feel. Full prompts are in `docs/prompts.md`.

## What's in here
```
CLAUDE.md                     project rules; points at docs/, defines "done"
CODING_STANDARDS.md           how code uses the tokens (read by /code-review)
.claude/settings.json         attribution off for this project too
.claude/skills/anti-slop-audit/  visual reviewer skill (run in a fresh session)
docs/brief.md                 audience, one action, tone, one idea, constraints
docs/DESIGN.md                tokens, type, layout, motion, defaults (on purpose only) and hard bans
docs/LOOK.md                  the AI tells and what to do instead
docs/copy.md                  voice, banned phrases, facts table, page copy
docs/references/              client-world photos + what to take from each
docs/plans/_template.md       plan-before-code template (small sites)
docs/prompts.md               the 13 steps with copy-paste prompts
docs/personas.md              critique personas (first-timer, hurried, skeptic, a11y, owner)
docs/checklist.md             per-client ship checklist
scripts/screenshot.mjs        375 / 768 / 1440 px screenshots + overflow & console checks
scripts/slop-scan.sh          grep scanner for code-level tells; exits 1 for CI
machine-setup/                settings, global commit hook, Husky helper, setup script
```

## Which skills do what
| Skill | Source | Used at |
|---|---|---|
| frontend-design | Anthropic | Always on: baseline taste |
| Impeccable (`/impeccable …`) | Paul Bakaus | Polish, typeset, audit; `document` makes DESIGN.md from an existing site |
| `/grill-me`, `/grill-with-docs` | Matt Pocock | Step 0 |
| `/prototype` | Matt Pocock | Step 3 |
| `/to-spec`, `/to-tickets` | Matt Pocock | Step 6 (bigger builds) |
| `/code-review` | Matt Pocock | Step 9 |
| `/pr`, `/handoff` | Matt Pocock | Step 12; long sessions |
| `anti-slop-audit` | this kit | Step 9 |
| `design:accessibility-review` | Claude design plugin | Step 11 |

Pocock's plugin also brings `/tdd` and `/diagnosing-bugs`, which are worth using on your non-web projects. You can ignore `triage`, `wayfinder` and the rest for most website work. If you'd rather not load them at all, install with `npx skills@latest add mattpocock/skills` and pick only the skills above.

## Add later, only when needed
- Autonomous screenshot loops: the design-loop or ui-loop plugins.
- Playwright MCP, if you'd rather Claude drive the browser directly than run `screenshot.mjs`.
- CI: run `sh scripts/slop-scan.sh src` before every deploy.

Don't stack more design skills on top. Competing design systems are their own tell, and each skill costs tokens.
