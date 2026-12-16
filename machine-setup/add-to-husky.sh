#!/usr/bin/env bash
# Husky sets a hooks folder for the repo, which overrides the global attribution hook.
# Run this from the repo root after Husky is set up (e.g. after /setup-pre-commit).
# Safe to run more than once.

set -euo pipefail

if [ ! -d .husky ]; then
  echo "No .husky folder here. Run this from the root of a repo that uses Husky."
  exit 1
fi

HOOK=.husky/commit-msg
MARK="# tessera-attribution-hook"
OLD_MARK="# webfoot-attribution-hook"  # earlier name; still counts as installed

if [ -f "$HOOK" ] && { grep -q "$MARK" "$HOOK" || grep -q "$OLD_MARK" "$HOOK"; }; then
  echo "$HOOK already strips AI attribution."
  exit 0
fi

BLOCK="$MARK
sed -i.bak \\
  -e '/^[Cc]o-[Aa]uthored-[Bb]y:.*[Aa]nthropic/d' \\
  -e '/^[Cc]o-[Aa]uthored-[Bb]y:.*[Cc]laude/d' \\
  -e '/Generated with .*Claude/d' \\
  \"\$1\" && rm -f \"\$1.bak\"
"

if [ -f "$HOOK" ]; then
  # Put the strip block first so the rest of the hook (e.g. commitlint) sees the clean message.
  tmp=$(mktemp)
  if head -n1 "$HOOK" | grep -q '^#!'; then
    { head -n1 "$HOOK"; printf '%s\n' "$BLOCK"; tail -n +2 "$HOOK"; } > "$tmp"
  else
    { printf '%s\n' "$BLOCK"; cat "$HOOK"; } > "$tmp"
  fi
  cat "$tmp" > "$HOOK" && rm -f "$tmp"
else
  printf '%s\n' "$BLOCK" > "$HOOK"
fi
chmod +x "$HOOK"
echo "Added attribution stripping to $HOOK. Commit it so it applies on every machine."
