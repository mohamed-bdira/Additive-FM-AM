#!/usr/bin/env sh
# Installs Cortexia for the current user: the VST3 into ~/.vst3 and the app into ~/.local/bin.
set -eu
cd "$(dirname "$0")"
mkdir -p "$HOME/.vst3" "$HOME/.local/bin"
rm -rf "$HOME/.vst3/Cortexia.vst3"
cp -r Cortexia.vst3 "$HOME/.vst3/"
cp Cortexia "$HOME/.local/bin/cortexia"
echo "Installed ~/.vst3/Cortexia.vst3 and ~/.local/bin/cortexia"
