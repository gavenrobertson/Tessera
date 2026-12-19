#!/usr/bin/env bash
# One-time setup for each computer you code on (macOS, Linux, or Git Bash on Windows).
#
#   bash machine-setup/setup-machine.sh            # attribution off + commit hook
#   bash machine-setup/setup-machine.sh --skills   # also install the design skills
#   bash machine-setup/setup-machine.sh --no-hook  # skip the global git hook
#
# Safe to run more than once.

set -euo pipefail

INSTALL_SKILLS=0
INSTALL_HOOK=1
for arg in "$@"; do
  case "$arg" in
    --skills) INSTALL_SKILLS=1 ;;
    --no-hook) INSTALL_HOOK=0 ;;
    *) echo "Unknown option: $arg"; exit 1 ;;
  esac
done

CLAUDE_DIR="$HOME/.claude"
SETTINGS="$CLAUDE_DIR/settings.json"
mkdir -p "$CLAUDE_DIR"

echo "1) Turning off Claude attribution in $SETTINGS"
if [ -f "$SETTINGS" ]; then
  cp "$SETTINGS" "$SETTINGS.bak"
  echo "   backed up existing settings to settings.json.bak"
fi

merge_with_python() {
  "$1" - "$SETTINGS" <<'PY'
import json, os, sys
path = sys.argv[1]
data = {}
if os.path.exists(path) and os.path.getsize(path) > 0:
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
data["attribution"] = {"commit": "", "pr": "", "sessionUrl": False}
data.pop("includeCoAuthoredBy", None)  # deprecated key
with open(path, "w", encoding="utf-8") as f:
    json.dump(data, f, indent=2)
    f.write("\n")
PY
}

merge_with_node() {
  node - "$SETTINGS" <<'JS'
const fs = require("fs");
const p = process.argv[2];
let data = {};
if (fs.existsSync(p) && fs.statSync(p).size > 0) data = JSON.parse(fs.readFileSync(p, "utf8"));
data.attribution = { commit: "", pr: "", sessionUrl: false };
delete data.includeCoAuthoredBy;
fs.writeFileSync(p, JSON.stringify(data, null, 2) + "\n");
JS
}

if command -v python3 >/dev/null 2>&1; then
  merge_with_python python3
elif command -v python >/dev/null 2>&1; then
  merge_with_python python
elif command -v node >/dev/null 2>&1; then
  merge_with_node
elif [ ! -s "$SETTINGS" ]; then
  printf '{\n  "attribution": {\n    "commit": "",\n    "pr": "",\n    "sessionUrl": false\n  }\n}\n' > "$SETTINGS"
else
  echo "   Couldn't find python or node to merge into your existing settings."
  echo "   Add this to $SETTINGS by hand:"
  cat "$(dirname "$0")/claude-settings.json"
  exit 1
fi
echo "   done. Start a new Claude Code session for it to take effect."

if [ "$INSTALL_HOOK" -eq 1 ]; then
  echo ""
  echo "2) Installing a global commit-msg hook that strips AI attribution"
  existing=$(git config --global --get core.hooksPath || true)
  HOOKS_DIR="${existing:-$HOME/.githooks}"
  HOOKS_DIR="${HOOKS_DIR/#\~/$HOME}"
  mkdir -p "$HOOKS_DIR"
  if [ -f "$HOOKS_DIR/commit-msg" ] && ! grep -qE '(tessera|webfoot)-attribution-hook' "$HOOKS_DIR/commit-msg"; then
    echo "   $HOOKS_DIR/commit-msg already exists and isn't ours. Not overwriting."
    echo "   Merge machine-setup/commit-msg into it by hand."
  else
    cp "$(dirname "$0")/commit-msg" "$HOOKS_DIR/commit-msg"
    chmod +x "$HOOKS_DIR/commit-msg"
    git config --global core.hooksPath "$HOOKS_DIR"
    echo "   installed to $HOOKS_DIR (git core.hooksPath)"
    echo "   Note: this replaces each repo's own .git/hooks. For repos using Husky,"
    echo "   copy commit-msg into that project's hooks instead."
  fi
fi

echo ""
echo "3) Git identity (this is who GitHub credits):"
echo "   user.name  = $(git config --global user.name || echo '<not set>')"
echo "   user.email = $(git config --global user.email || echo '<not set>')"

if [ "$INSTALL_SKILLS" -eq 1 ]; then
  echo ""
  echo "4) Installing design skills (needs Node/npx)"
  npx --yes skills add anthropics/skills/frontend-design || echo "   frontend-design install failed; try the Claude Code plugin marketplace"
  npx --yes skills add pbakaus/impeccable || echo "   impeccable install failed; try: /plugin marketplace add pbakaus/impeccable"
  if command -v claude >/dev/null 2>&1; then
    claude plugin install mattpocock-skills@claude-plugins-official \
      || echo "   mattpocock-skills install failed; try: npx skills@latest add mattpocock/skills"
  else
    echo "   Claude Code CLI not found; install Matt Pocock's skills later with:"
    echo "   claude plugin install mattpocock-skills@claude-plugins-official"
  fi
  echo "   In each new project, run /setup-matt-pocock-skills once (pick local markdown, docs/)."
fi

echo ""
echo "Check it worked: make a test commit through Claude Code, then run"
echo "   git log -1 --format=%B"
echo "There should be no Co-Authored-By or 'Generated with Claude Code' line."
