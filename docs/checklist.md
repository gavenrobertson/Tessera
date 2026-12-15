# Per-client checklist

**Before design**
- [ ] Brief and Facts filled in with `/grill-me` (`docs/brief.md`, `docs/copy.md`)
- [ ] At least one real reference from the subject's world, photographed or linked (`docs/references/`)
- [ ] The one idea and signature feature chosen (feature mining)
- [ ] 5 directions generated, safest two discarded
- [ ] Shortlist seen as real variants (`/prototype`), one picked
- [ ] DESIGN.md committed: tokens, and a reason for every default used (Chosen on purpose)

**Build**
- [ ] v0 skeleton approved by the client
- [ ] Every section planned before it was built (plan file or ticket)
- [ ] Screenshot loop run at 375, 768 and 1440 px; two clean passes per section
- [ ] `scripts/slop-scan.sh` clean
- [ ] Real copy in, no filler phrases; every guessed fact confirmed with the client

**Review (fresh session)**
- [ ] `anti-slop-audit` clean
- [ ] `/code-review` clean on both axes (standards and spec)
- [ ] Bolder pass done: one layout move, one type moment, one client-specific interaction
- [ ] Persona reviews done (first-timer, someone in a hurry, owner)
- [ ] Accessibility review clean (`design:accessibility-review` or `/impeccable audit`)
- [ ] The "AI made this" test: show a real person and say "AI made this." If they believe you right away, it isn't done.

**Ship**
- [ ] Commits clean: `git log --format=%B | grep -i -E "co-authored|generated with"` returns nothing
- [ ] PR written with `/pr`, with before/after screenshots
