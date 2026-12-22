#!/usr/bin/env bash
# Builds dist/Cortexia-<version>-Linux.tar.gz from an existing Release build.
#   packaging/linux/package.sh [build-dir]
set -euo pipefail
cd "$(dirname "$0")/../.."

build="${1:-build}"
version="$(sed -nE 's/^project\(Cortexia VERSION ([0-9.]+).*/\1/p' CMakeLists.txt)"
artefacts="$build/Cortexia_artefacts/Release"
[ -d "$artefacts" ] || artefacts="$build/Cortexia_artefacts"
name="Cortexia-$version-Linux"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

mkdir -p dist "$work/$name"
cp -r "$artefacts/VST3/Cortexia.vst3" "$artefacts/Standalone/Cortexia" packaging/linux/install.sh "$work/$name/"
strip "$work/$name/Cortexia" "$work/$name"/Cortexia.vst3/Contents/*/Cortexia.so
tar -C "$work" -czf "dist/$name.tar.gz" "$name"
echo "dist/$name.tar.gz"
