#!/usr/bin/env bash
# Download Noto Sans CJK Regular (shared OTC) + Noto Color Emoji into assets/fonts/.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
FONTS="${ROOT}/assets/fonts"
# noto-cjk's Sans2.004 release (tag Sans2.004). Its OTC, git blob a2033d0e4e53f568c3f418a7d5d8c951af3f76c1, is the
# file in assets/fonts/; noto-cjk last changed it in commit 165c01b46ea533872e002e0785ff17e44f6d97d8.
NOTO_CJK_REF="523d033d6cb47f4a80c58a35753646f5c3608a78"
NOTO_CJK_OTC_URL="https://github.com/notofonts/noto-cjk/raw/${NOTO_CJK_REF}/Sans/OTC/NotoSansCJK-Regular.ttc"
NOTO_COLOR_EMOJI_URL="https://github.com/googlefonts/noto-emoji/raw/main/fonts/NotoColorEmoji.ttf"

mkdir -p "${FONTS}"

download() {
  local url="$1"
  local dest="$2"
  if [[ -f "${dest}" ]]; then
    echo "  skip (exists): $(basename "${dest}")"
    return 0
  fi
  echo "  fetch: $(basename "${dest}")"
  curl -fsSL "${url}" -o "${dest}.part"
  mv "${dest}.part" "${dest}"
}

echo "==> Noto Sans CJK Regular (shared OTC: JP/KR/SC/TC/HK + Mono)"
download "${NOTO_CJK_OTC_URL}" "${FONTS}/NotoSansCJK-Regular.ttc"

# Remove superseded per-language OTFs (outlines were duplicated ~4x on disk).
for old in NotoSansCJKsc-Regular.otf NotoSansCJKjp-Regular.otf NotoSansCJKkr-Regular.otf NotoSansCJKtc-Regular.otf; do
  if [[ -f "${FONTS}/${old}" ]]; then
    echo "  remove superseded: ${old}"
    rm -f "${FONTS}/${old}"
  fi
done

echo "==> Noto Sans SC Medium + Bold (Chinese in medium / bold text; licence: NotoSansSC-LICENSE.txt)"
NOTO_SC_SUBSET_URL="https://github.com/notofonts/noto-cjk/raw/f8d157532fbfaeda587e826d4cd5b21a49186f7c/Sans/SubsetOTF/SC"
download "${NOTO_SC_SUBSET_URL}/NotoSansSC-Medium.otf" "${FONTS}/NotoSansSC-Medium.otf"
download "${NOTO_SC_SUBSET_URL}/NotoSansSC-Bold.otf" "${FONTS}/NotoSansSC-Bold.otf"

echo "==> Noto Color Emoji (CBDT)"
download "${NOTO_COLOR_EMOJI_URL}" "${FONTS}/NotoColorEmoji.ttf"

# Keep monochrome face as secondary fallback for environments without color glyphs.
echo "==> Noto Emoji monochrome (secondary fallback)"
if [[ ! -f "${FONTS}/NotoEmoji-Regular.ttf" ]]; then
  echo "  missing NotoEmoji-Regular.ttf — copy from an RmlUi samples tree or restore from git history"
fi

# Each font's *-LICENSE.txt is committed: its source, its copyright line (from the font's name table) and the full
# OFL text. A new or updated font updates it and its section in THIRD_PARTY_NOTICES.md in the same change.

if [[ -f "${FONTS}/NotoSansSC-Regular.subset.ttf" ]]; then
  echo "==> Removing superseded UI subset font"
  rm -f "${FONTS}/NotoSansSC-Regular.subset.ttf"
fi

echo "==> Done. Font sizes:"
ls -lh "${FONTS}"/NotoSansCJK-Regular.ttc "${FONTS}"/NotoColorEmoji.ttf "${FONTS}"/NotoEmoji-Regular.ttf 2>/dev/null || true
