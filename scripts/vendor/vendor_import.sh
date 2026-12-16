#!/usr/bin/env bash
# Populate third_party/ from upstream tags: this tree's own vendored code, each tree by its own import script. SQLite,
# zlib, googletest and qrcodegen are pp-cpp-third-party's, curl is pp-cpp-core's, FreeType / HarfBuzz / LunaSVG
# pp-cpp-ui's, SDL3 / SDL3_image pp-cpp-sdl's, the PQ natives pp-cpp-crypto's. Safe to re-run when bumping versions.
#   vendor_import.sh            import every tree
#   vendor_import.sh quirc      import the named trees
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
VENDOR="${ROOT}/scripts/vendor"

# name -> import script (beside this one). Each pins its tag and commit and keeps the tree's own CMakeLists.txt;
# third_party/UPSTREAM.json is edited by hand with the tag.
declare -A IMPORTERS=(
  [quirc]="quirc_import.sh"
)
DEFAULT_ORDER=(quirc)

if [[ $# -gt 0 ]]; then
  ORDER=("$@")
else
  ORDER=("${DEFAULT_ORDER[@]}")
fi

for name in "${ORDER[@]}"; do
  if [[ -z "${IMPORTERS[$name]+x}" ]]; then
    echo "error: unknown vendored dependency '${name}' (known: ${!IMPORTERS[*]})" >&2
    exit 1
  fi
  echo "==> ${name}"
  bash "${VENDOR}/${IMPORTERS[$name]}"
done

echo "Done. Review changes; if a tag moved, update its third_party/UPSTREAM.json entry (version, tag) and its section in THIRD_PARTY_NOTICES.md, then commit."
