#!/usr/bin/env bash
# Guard feature-layer include edges. See src/feature/README.md.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
# shellcheck source=scripts/check/source_trees.sh
source "$ROOT/scripts/check/source_trees.sh"
FAIL=0

check_absent() {
  local label="$1"
  local pattern="$2"
  local path="$3"
  local trees=() tree
  while IFS= read -r tree; do trees+=("$tree"); done < <(src_trees "$path")
  [[ ${#trees[@]} -gt 0 ]] || return 0
  if rg -q --glob '*.{h,hpp,c,cc,cpp,cxx}' "$pattern" "${trees[@]}" 2>/dev/null; then
    echo "FAIL: $label"
    rg --glob '*.{h,hpp,c,cc,cpp,cxx}' "$pattern" "${trees[@]}" || true
    FAIL=1
  fi
}

check_absent "feature must not include app/" \
  '#include "app/' src/feature

check_absent "feature must not include gui/" \
  '#include "gui/' src/feature

check_absent "settings must not include conversations/" \
  '#include "feature/conversations/' src/feature/settings
check_absent "settings must not include retired feature/ui/" \
  '#include "feature/ui/' src/feature/settings
check_absent "settings must not include gui/" \
  '#include "gui/' src/feature/settings

check_absent "ai must not include conversations/" \
  '#include "feature/conversations/' src/feature/ai
check_absent "ai must not include retired feature/ui/" \
  '#include "feature/ui/' src/feature/ai
check_absent "ai must not include gui/" \
  '#include "gui/' src/feature/ai

for module in broadcast settings ai; do
  check_absent "$module must not include feature/product/ (only app/ and gui/ compose it)" \
    '#include "feature/product/' "src/feature/$module"
done
# The presenters are the app's (capability-repos CR019): only app/ and gui/ (and pp-app-probe) read them.
for module in broadcast settings ai product; do
  check_absent "$module must not include feature/presenters/ (only app/ and gui/ use them)" \
    '#include "feature/presenters/' "src/feature/$module"
done

# The comms modules (the conversations hub, calls, live, …) are pp-cpp-comms' (CR030): its own gate keeps a module to
# itself and the modules below it; check_module_interface.py keeps this tree to their interface.

# Broadcast is a sibling of calls (media-client-layers L001 / B008): shared layers only.
check_absent "broadcast must not include calls/" \
  '#include "feature/calls/' src/feature/broadcast
check_absent "broadcast must not include conversations/" \
  '#include "feature/conversations/' src/feature/broadcast
check_absent "broadcast must not include feature/ai/" \
  '#include "feature/ai/' src/feature/broadcast
check_absent "broadcast must not include gui/" \
  '#include "gui/' src/feature/broadcast


# Include-path bans for retired feature folders (chat → gui/chat; ui → gui; messaging → conversations).
check_absent "must not include retired feature/chat/ path" \
  '#include "feature/chat/' src
check_absent "must not include retired feature/ui/ path" \
  '#include "feature/ui/' src
check_absent "must not include retired feature/messaging/ path" \
  '#include "feature/messaging/' src
for moved in registration node call_media; do
  check_absent "feature/$moved/ moved to domain/$moved/" "#include \"feature/$moved/" src
done
check_absent "must not include retired nested conversations/calls/ path" \
  '#include "feature/conversations/calls/' src

if [[ "$FAIL" -ne 0 ]]; then
  exit 1
fi

echo "OK: feature include edges"
