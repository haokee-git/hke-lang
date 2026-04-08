#!/usr/bin/env bash
# dist.sh — Build HKE Lang and assemble the distributable hke-lang/ folder.
#
# Output layout:
#   hke-lang/
#   ├── hke.exe
#   ├── hlsp.exe
#   ├── lib/          (standard library .hke files)
#   └── hke-lang-*.vsix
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
    # npm ci is preferred; fall back to npm install if no lockfile
    if [[ -f package-lock.json ]]; then
      npm ci --quiet 2>/dev/null || npm install --quiet
    else
      npm install --quiet
    fi
    npm run compile --quiet
    # vsce may be installed locally or globally
    if [[ -x node_modules/.bin/vsce ]]; then
      node_modules/.bin/vsce package --no-dependencies 2>/dev/null \
        || node_modules/.bin/vsce package
    else
      npx --no-install vsce package --no-dependencies 2>/dev/null \
        || npx --no-install vsce package
    fi
  )
  VSIX_PATH="$(ls "$EXT_DIR"/hke-lang-*.vsix 2>/dev/null | sort -V | tail -1)"
  ok "extension packaged: $(basename "$VSIX_PATH")"
fi

# ── 4. Assemble dist folder ───────────────────────────────────────────────────
status "Assembling $DIST_DIR"
rm -rf "$DIST_DIR"
mkdir -p "$DIST_DIR"

# Executables
cp "$BUILD_DIR/bin/hke.exe"  "$DIST_DIR/hke.exe"
cp "$BUILD_DIR/bin/hlsp.exe" "$DIST_DIR/hlsp.exe"
ok "copied hke.exe, hlsp.exe"

# Standard library
cp -r "$ROOT/lib" "$DIST_DIR/lib"
ok "copied lib/"

# VS Code extension (if built)
if [[ -n "$VSIX_PATH" && -f "$VSIX_PATH" ]]; then
  cp "$VSIX_PATH" "$DIST_DIR/"
  ok "copied $(basename "$VSIX_PATH")"
fi

# ── 5. Summary ────────────────────────────────────────────────────────────────
echo ""
echo -e "${bold}Distribution ready:${reset} $DIST_DIR"
find "$DIST_DIR" -maxdepth 2 | sort | sed 's|'"$DIST_DIR"'||' | sed 's|^/||' \
  | sed 's|^|    |'
echo ""
echo -e "${green}Done.${reset}"
