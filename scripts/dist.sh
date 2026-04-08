#!/usr/bin/env bash
# dist.sh — Build HKE Lang and assemble the distributable hke-lang/ folder.
#
# Output layout:
#   hke-lang/
#   ├── bin/
#   │   ├── hke.exe
#   │   └── hlsp.exe
#   ├── extension/
#   │   └── hke-lang-*.vsix
#   ├── lib/          (standard library .hke files)
#   └── LICENSE
#
# Usage:
#   bash scripts/dist.sh            # full build + package
#   bash scripts/dist.sh --no-ext   # skip VS Code extension packaging
# ──────────────────────────────────────────────────────────────────────────────

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$SCRIPT_DIR/.."
BUILD_DIR="$ROOT/build"
DIST_DIR="$ROOT/hke-lang"
EXT_DIR="$ROOT/extension"

SKIP_EXT=0
for arg in "$@"; do
  [[ "$arg" == "--no-ext" ]] && SKIP_EXT=1
done

# ── Colour helpers ────────────────────────────────────────────────────────────
bold="\033[1m"; green="\033[1;32m"; cyan="\033[1;36m"; reset="\033[0m"
status() { echo -e "${bold}==>${reset} ${cyan}$1${reset}"; }
ok()     { echo -e "    ${green}ok${reset}  $1"; }

# ── 1. Configure (if build dir is missing or cache is gone) ──────────────────
status "Configuring cmake"
if [[ ! -f "$BUILD_DIR/CMakeCache.txt" ]]; then
  cmake -S "$ROOT" -B "$BUILD_DIR" -G "MinGW Makefiles" \
        -DCMAKE_BUILD_TYPE=Release
  ok "cmake configured"
else
  ok "cmake already configured, skipping"
fi

# ── 2. Build ──────────────────────────────────────────────────────────────────
status "Building hke and hlsp"
cmake --build "$BUILD_DIR" --target hke hlsp
ok "build complete"

# ── 3. VS Code extension ──────────────────────────────────────────────────────
VSIX_PATH=""
if [[ $SKIP_EXT -eq 0 ]]; then
  status "Packaging VS Code extension"
  (
    cd "$EXT_DIR"
    if [[ -f package-lock.json ]]; then
      npm ci --quiet 2>/dev/null || npm install --quiet
    else
      npm install --quiet
    fi
    npm run compile --quiet
    if [[ -x node_modules/.bin/vsce ]]; then
      node_modules/.bin/vsce package
    else
      npx --no-install vsce package
    fi
  )
  VSIX_PATH="$(ls "$EXT_DIR"/hke-lang-*.vsix 2>/dev/null | sort -V | tail -1)"
  ok "extension packaged: $(basename "$VSIX_PATH")"
fi

# ── 4. Assemble dist folder ───────────────────────────────────────────────────
status "Assembling $DIST_DIR"
# 保留已有的 vsix（--no-ext 时不会重新打包）
SAVED_VSIX=""
if [[ $SKIP_EXT -eq 1 ]]; then
  _vsix="$(ls "$DIST_DIR"/extension/hke-lang-*.vsix 2>/dev/null | head -1)"
  if [[ -n "$_vsix" && -f "$_vsix" ]]; then
    SAVED_VSIX="$(mktemp -d)/$(basename "$_vsix")"
    cp "$_vsix" "$SAVED_VSIX"
  fi
fi
rm -rf "$DIST_DIR"
mkdir -p "$DIST_DIR/bin"
mkdir -p "$DIST_DIR/extension"

# CLI tools
mv "$BUILD_DIR/bin/hke.exe"  "$DIST_DIR/bin/hke.exe"
mv "$BUILD_DIR/bin/hlsp.exe" "$DIST_DIR/bin/hlsp.exe"
ok "moved bin/hke.exe, bin/hlsp.exe"

# Standard library
cp -r "$ROOT/lib" "$DIST_DIR/lib"
ok "copied lib/"

# License
cp "$ROOT/LICENSE" "$DIST_DIR/LICENSE"
ok "copied LICENSE"

# VS Code extension
if [[ -n "$VSIX_PATH" && -f "$VSIX_PATH" ]]; then
  mv "$VSIX_PATH" "$DIST_DIR/extension/"
  ok "moved extension/$(basename "$VSIX_PATH")"
elif [[ -n "$SAVED_VSIX" && -f "$SAVED_VSIX" ]]; then
  mv "$SAVED_VSIX" "$DIST_DIR/extension/"
  ok "kept extension/$(basename "$SAVED_VSIX")"
fi

# ── 5. Summary ────────────────────────────────────────────────────────────────
echo ""
echo -e "${bold}Distribution ready:${reset} $DIST_DIR"
find "$DIST_DIR" -maxdepth 3 | sort | sed 's|'"$DIST_DIR"'||' | sed 's|^/||' \
  | sed 's|^|    |'
echo ""
echo -e "${green}Done.${reset}"
