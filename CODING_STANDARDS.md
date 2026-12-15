# Coding standards

Read by `/code-review` and by anyone building here. Visual rules live in `docs/DESIGN.md`. This file covers how the code uses them.

## Design tokens
- Colors, spacing, radius, fonts and easing come from the CSS variables in `docs/DESIGN.md`. No raw hex/rgb/oklch values in components, and no spacing values off the scale.
- New tokens are added to DESIGN.md first, with a reason, then used.
- Nothing from DESIGN.md's **Hard bans**. A **Default** is used only if it's listed under Chosen on purpose; `slop-scan.sh` checks this. A one-off exception carries a `slop-ok` comment.

## HTML
- Semantic elements first: `header`, `nav`, `main`, `section` with a heading, `footer`, `button` for actions, `a` for navigation.
- One `h1` per page; headings don't skip levels.
- Every image has meaningful `alt` text (or `alt=""` if it's decorative), plus `width`/`height` to prevent layout shift.
- Form fields have visible labels. Phone numbers are `tel:` links; addresses link to maps.

## CSS
- Mobile first. Check at 375, 768 and 1440 px.
- No fixed widths that can overflow at 375 px.
- `:focus-visible` styles on every interactive element.
- All motion sits inside `@media (prefers-reduced-motion: no-preference)`.
- Hover changes color or underline, never scale.

## JavaScript
- The page works and reads fine without JS; JS adds the signature interaction.
- Live, time-based elements (countdowns, open-now badges) compute in the site owner's time zone, not the visitor's.
- No new dependency for something a few lines of code can do.

## Content
- Copy comes from `docs/copy.md`. No lorem ipsum or invented facts in committed code.
- Images are the client's own, or public domain with a credit caption. No stock.

## Git
- Small commits, one section or feature each.
- No AI attribution in commits, PRs, comments or files.
