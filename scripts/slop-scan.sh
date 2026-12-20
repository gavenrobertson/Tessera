#!/bin/sh
# Scan source files for AI-generated design tells.
# Usage: sh scripts/slop-scan.sh [folder]   (default: src)
# If the folder holds no web files (in this repo src/ is C++ only) and site/
# does, site/ is scanned instead, so the check never passes by scanning nothing.
#
# Two tiers, matching docs/DESIGN.md:
#   DEFAULT  - allowed if DESIGN.md names it under "### Chosen on purpose"
#              (e.g. a line mentioning Inter lets Inter through). Otherwise it's flagged.
#   BAN      - always flagged.
# Exit code 1 if anything is flagged, so it can run in CI before deploys.
# To allow one specific line, add the comment  slop-ok  on that line.
#
# Catches code-level tells only. Layout patterns (centered hero + 3 cards,
# weak hierarchy) still need the screenshot loop and the anti-slop-audit skill.

DIR="${1:-src}"
DESIGN="${DESIGN_FILE:-docs/DESIGN.md}"
if [ ! -d "$DIR" ]; then
  echo "slop-scan: folder '$DIR' not found" >&2
  exit 2
fi

# Text of the "Chosen on purpose" section, minus template placeholder lines.
CHOSEN=""
if [ -f "$DESIGN" ]; then
  CHOSEN=$(awk '
    /^### Chosen on purpose/ {on=1; next}
    on && /^#/ {exit}
    on && !/^- *</ && !/^</ {print}
  ' "$DESIGN")
fi

INCLUDE='--include=*.html --include=*.htm --include=*.css --include=*.scss --include=*.js --include=*.jsx --include=*.ts --include=*.tsx --include=*.vue --include=*.svelte --include=*.astro --include=*.md --include=*.mdx --include=*.njk --include=*.liquid --include=*.php'
EXCLUDE='--exclude-dir=node_modules --exclude-dir=dist --exclude-dir=build --exclude-dir=.next --exclude-dir=.astro --exclude-dir=.git'

# True if folder $1 holds at least one file the scan reads.
has_web_files() {
  # shellcheck disable=SC2086
  grep -rlE '' $INCLUDE $EXCLUDE -- "$1" 2>/dev/null | head -n 1 | grep -q .
}

if ! has_web_files "$DIR"; then
  if [ "$DIR" != "site" ] && [ -d site ] && has_web_files site; then
    echo "slop-scan: '$DIR' has no web files; scanning 'site' instead."
    DIR=site
  else
    echo "slop-scan: '$DIR' has no files to scan (html, css, js, md...). Pass the folder that holds the site." >&2
    exit 2
  fi
fi

hits=0
justified=""

scan() {
  # shellcheck disable=SC2086
  grep -rnE $2 $INCLUDE $EXCLUDE -- "$1" "$DIR" 2>/dev/null | grep -v 'slop-ok'
}

report() {
  tier="$1"; label="$2"; out="$3"
  count=$(printf '%s\n' "$out" | wc -l | tr -d ' ')
  echo ""
  echo "== [$tier] $label ($count)"
  printf '%s\n' "$out" | head -n 15
  [ "$count" -gt 15 ] && echo "   ... and $((count - 15)) more"
  hits=$((hits + count))
}

# default <label> <pattern> <grep flags> <keyword regex that justifies it in Chosen on purpose>
default() {
  out=$(scan "$2" "$3")
  [ -z "$out" ] && return
  if [ -n "$CHOSEN" ] && printf '%s\n' "$CHOSEN" | grep -qiE "$4"; then
    justified="$justified\n   - $1"
    return
  fi
  report "DEFAULT, no reason in DESIGN.md" "$1" "$out"
}

# ban <label> <pattern> <grep flags>
ban() {
  out=$(scan "$2" "$3")
  [ -n "$out" ] && report "BAN" "$1" "$out"
}

# --- Defaults: fine when chosen on purpose -------------------------------
default "Inter"  "font-family:[[:space:]]*[\"']?Inter[\"' ,;]|family=Inter\b"   "-i" '\binter\b'
default "Roboto" "font-family:[[:space:]]*[\"']?Roboto[\"' ,;]|family=Roboto\b" "-i" '\broboto\b'
default "Geist"  "font-family:[[:space:]]*[\"']?Geist[\"' ,;]|family=Geist\b|geist/font" "-i" '\bgeist\b'
default "Indigo / violet / purple" '(indigo|violet|purple)-[0-9]{2,3}|#6366f1|#8b5cf6|#7c3aed|#4f46e5|#a855f7' "-i" 'indigo|violet|purple'
default "Gradient text" 'bg-clip-text|background-clip:[[:space:]]*text|-webkit-text-fill-color:[[:space:]]*transparent' "" 'gradient'
default "Gradient fills" 'bg-gradient-to-|linear-gradient\(|radial-gradient\(' "" 'gradient'
default "Cream background" '#faf8f5|#fdfbf7|#f5f1e8|bg-stone-50|bg-amber-50' "-i" 'cream'
default "Stock shadcn card" 'rounded-lg border bg-card shadow-sm' "" 'shadcn'
default "Large uniform rounding / pills" 'rounded-(2xl|3xl|full)' "" 'round|pill'
default "Scale on hover" 'hover:scale-|:hover[^{]*\{[^}]*transform:[[:space:]]*scale' "" 'scale'
default "Pure white" '#ffffff\b|#fff\b|\bbg-white\b|\btext-white\b|rgb\(255,[[:space:]]*255,[[:space:]]*255\)|:[[:space:]]*white\b' "-i" '\bwhite\b|#fff'
default "Glow shadow" 'shadow-(indigo|violet|purple|cyan|fuchsia|pink)-[0-9]{2,3}|box-shadow:[^;]*0 0 [0-9]{2,}px' "-i" 'glow'

# --- Hard bans --------------------------------------------------------------
ban "Pure black" '#000000\b|#000\b|\bbg-black\b|\btext-black\b|rgb\(0,[[:space:]]*0,[[:space:]]*0\)' "-i"
ban "Bounce / elastic easing" 'animate-bounce|ease-(bounce|elastic)|easeOutBack|easeOutElastic|cubic-bezier\([^)]*,[[:space:]]*-[0-9.]+' "-i"
ban "Emoji (possible emoji icons)" '🚀|✨|⚡|🔥|💡|🎯|✅|🌟|💪|🙌|📈|🛠|🔒|⭐|🎉|👋|🙏|❤|💼|📱|🧠|🤝' ""
ban "Filler copy" '\b(unleash|supercharge|seamless(ly)?|elevate|empower(ing)?|journey|boost your|cutting-edge|world-class|next-level|game-chang|revolutioni[sz]e|one-stop shop|look no further)\b' "-i"

if [ -n "$justified" ]; then
  echo ""
  printf "Defaults in use, with a reason in DESIGN.md:%b\n" "$justified"
fi

echo ""
if [ "$hits" -gt 0 ]; then
  echo "slop-scan: $hits flagged in $DIR. Fix them, or for a default you mean to use, add the reason under 'Chosen on purpose' in $DESIGN."
  exit 1
fi
echo "slop-scan: clean ($DIR). Layout tells still need the screenshot loop."
exit 0
