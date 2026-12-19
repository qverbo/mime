#!/bin/bash
# Builds macOS installer packages from the built plugin bundles.
# usage: build_pkg.sh <version> <build dir> <out dir>
set -euo pipefail
VERSION="$1"; BUILD="$2"; OUT="$3"
mkdir -p "$OUT"
WORK="$(mktemp -d)"

declare -a NAMES=("MIME" "FILIPINA RAGE" "HEX GATE" "POSSESSION" "DANCE CHANCE!")
declare -a TARGETS=("MIME" "FilipinaRage" "HexGate" "Possession" "DanceChance")
declare -a IDS=("mime" "filipinarage" "hexgate" "possession" "dancechance")

component_pkgs=()
for i in "${!NAMES[@]}"; do
  name="${NAMES[$i]}"; target="${TARGETS[$i]}"; id="${IDS[$i]}"
  root="$WORK/root-$id"
  mkdir -p "$root/Library/Audio/Plug-Ins/VST3" "$root/Library/Audio/Plug-Ins/Components"
  cp -R "$BUILD/${target}_artefacts/Release/VST3/${name}.vst3" "$root/Library/Audio/Plug-Ins/VST3/"
  cp -R "$BUILD/${target}_artefacts/Release/AU/${name}.component" "$root/Library/Audio/Plug-Ins/Components/"
  # ad-hoc sign so Apple Silicon will load them
  codesign --force --deep --sign - "$root/Library/Audio/Plug-Ins/VST3/${name}.vst3"
  codesign --force --deep --sign - "$root/Library/Audio/Plug-Ins/Components/${name}.component"
  pkgbuild --root "$root" --identifier "com.qverbo.$id" --version "$VERSION" --install-location / "$WORK/$id.pkg"
  component_pkgs+=("$WORK/$id.pkg")
done

# MIME on its own
productbuild --package "$WORK/mime.pkg" "$OUT/MIME-Mac-Installer.pkg"

# everything
args=()
for p in "${component_pkgs[@]}"; do args+=(--package "$p"); done
productbuild "${args[@]}" "$OUT/qverbo-Plugins-Mac-Installer.pkg"

ls -la "$OUT"
