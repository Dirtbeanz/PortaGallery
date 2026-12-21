#!/usr/bin/env bash
set -euo pipefail

LINUX_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PROJECT_DIR="$(cd "$LINUX_DIR/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$PROJECT_DIR/build/native-linux-appimage}"
APP_DIR="${APP_DIR:-$PROJECT_DIR/build/native-appimage/AppDir}"
OUTPUT="${OUTPUT:-$PROJECT_DIR/dist/PortaGallery-x86_64.AppImage}"
ICON="$LINUX_DIR/packaging/portagallery.png"

find_qt_plugins() {
  local q out
  for q in qtpaths6 qtpaths; do
    if command -v "$q" >/dev/null 2>&1; then
      out="$("$q" --query QT_INSTALL_PLUGINS 2>/dev/null || true)"
      if [ -n "$out" ] && [ -d "$out" ]; then
        printf '%s\n' "$out"
        return 0
      fi
    fi
  done
  for q in qmake6 qmake-qt6 qmake; do
    if command -v "$q" >/dev/null 2>&1; then
      out="$("$q" -query QT_INSTALL_PLUGINS 2>/dev/null || true)"
      if [ -n "$out" ] && [ -d "$out" ]; then
        printf '%s\n' "$out"
        return 0
      fi
    fi
  done
  for out in /usr/lib/qt6/plugins /usr/lib/x86_64-linux-gnu/qt6/plugins; do
    if [ -d "$out" ]; then
      printf '%s\n' "$out"
      return 0
    fi
  done
  return 1
}

QT_PLUGIN_DIR="${QT_PLUGIN_DIR:-$(find_qt_plugins || true)}"
if [ -z "$QT_PLUGIN_DIR" ] || [ ! -d "$QT_PLUGIN_DIR" ]; then
  echo "error: Qt plugin folder not found. Set QT_PLUGIN_DIR." >&2
  exit 1
fi

APPIMAGETOOL="${APPIMAGETOOL:-}"
if [ -z "$APPIMAGETOOL" ]; then
  if command -v appimagetool >/dev/null 2>&1; then
    APPIMAGETOOL="$(command -v appimagetool)"
  elif [ -x "$HOME/.local/bin/appimagetool" ]; then
    APPIMAGETOOL="$HOME/.local/bin/appimagetool"
  else
    echo "error: appimagetool not found. Install it or set APPIMAGETOOL." >&2
    exit 1
  fi
fi

if [ ! -f "$ICON" ]; then
  echo "error: icon not found: $ICON" >&2
  exit 1
fi

echo "==> Building PortaGallery (Release)..."
cmake -S "$LINUX_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" -j"$(nproc)" --target portagallery portagallery_makeappdir

echo "==> Assembling AppDir..."
rm -rf "$APP_DIR"
cmake --install "$BUILD_DIR" --prefix "$APP_DIR/usr"
"$BUILD_DIR/portagallery_makeappdir" \
  --appdir "$APP_DIR" \
  --plugin-dir "$QT_PLUGIN_DIR" \
  --icon "$ICON"

echo "==> Packaging AppImage..."
mkdir -p "$(dirname "$OUTPUT")"
rm -f "$OUTPUT"
ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 "$APPIMAGETOOL" "$APP_DIR" "$OUTPUT"
chmod +x "$OUTPUT"

echo "==> Done: $OUTPUT"
