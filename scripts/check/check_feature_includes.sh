#!/usr/bin/env bash
# Guard the include edges of present, ai and product. See docs/architecture/SRC_LAYOUT.md.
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

check_absent "present must not include app/" \
  '#include "app/' src/present

check_absent "present must not include gui/" \
  '#include "gui/' src/present

check_absent "ai must not include gui/" \
  '#include "gui/' src/ai/hub

for dir in src/present/settings src/ai; do
  check_absent "${dir#src/} must not include product/ (only app/ and gui/ compose it)" \
    '#include "product/' "$dir"
done
# The presenters are the app's (capability-repos CR019): only app/ and gui/ (and pp-app-probe) read them.
for dir in src/ai src/product; do
  check_absent "${dir#src/} must not include present/ (only app/ and gui/ use it)" \
    '#include "present/' "$dir"
done

# The comms modules (the conversations hub, calls, live, …) are pp-cpp-comms' (CR030): its own gate keeps a module to
# itself and the modules below it; check_module_interface.py keeps this tree to their interface.

# src/feature/ is gone: its modules are present/, ai/hub/ and product/ (SRC_LAYOUT step 5).
check_absent "must not include the retired feature/ path" \
  '#include "feature/' src

if [[ "$FAIL" -ne 0 ]]; then
  exit 1
fi

echo "OK: present, ai and product include edges"
