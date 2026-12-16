# Sourced by the include checks. apps/<name>/src mirrors src/ (projects/capability-repos CR028), so a path a check
# names under src/ may sit in an app folder as well. modules/<name> (docs/architecture/SRC_LAYOUT.md) has its own
# include root and is held by check_capability_edges.py.
#
# src_trees PATH: PATH under $ROOT, plus apps/*/src/<rest> when PATH is src or
# src/<rest>; only the paths that exist, absolute, one per line.
src_trees() {
  local path="$1"
  local rest=""
  case "$path" in
    src) rest="" ;;
    src/*) rest="${path#src}" ;;
    *)
      [[ -e "$ROOT/$path" ]] && echo "$ROOT/$path"
      return 0
      ;;
  esac
  local tree
  for tree in "$ROOT/src" "$ROOT"/apps/*/src; do
    [[ -e "$tree$rest" ]] && echo "$tree$rest"
  done
  return 0
}
