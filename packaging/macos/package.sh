#!/usr/bin/env bash
# Builds dist/Cortexia-<version>-macOS.pkg from an existing Release build.
#
#   packaging/macos/package.sh [build-dir]
#
# Signing is controlled by the environment:
#   APP_IDENTITY        "Developer ID Application: ..."  signs the plugins and the app
#   INSTALLER_IDENTITY  "Developer ID Installer: ..."    signs the installer
#   APPLE_ID, APPLE_TEAM_ID, APPLE_APP_PASSWORD          notarise and staple the installer
# Without APP_IDENTITY the bundles get an ad-hoc signature, which only suits local testing.
set -euo pipefail
cd "$(dirname "$0")/../.."

build="${1:-build}"
version="$(sed -nE 's/^project\(Cortexia VERSION ([0-9.]+).*/\1/p' CMakeLists.txt)"
artefacts="$build/Cortexia_artefacts/Release"
[ -d "$artefacts" ] || artefacts="$build/Cortexia_artefacts"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir -p dist "$work/packages"

if [ -n "${APPLE_ID:-}" ] && { [ -z "${APP_IDENTITY:-}" ] || [ -z "${INSTALLER_IDENTITY:-}" ]; }; then
    echo "Notarisation needs both APP_IDENTITY and INSTALLER_IDENTITY" >&2
    exit 1
fi

component() # <id> <bundle in artefacts> <install folder>
{
    local root="$work/root-$1"
    mkdir -p "$root"
    ditto "$artefacts/$2" "$root/$(basename "$2")"

    if [ -n "${APP_IDENTITY:-}" ]; then
        codesign --force --deep --options runtime --timestamp \
                 --entitlements packaging/macos/entitlements.plist \
                 --sign "$APP_IDENTITY" "$root/$(basename "$2")"
    else
        codesign --force --deep --sign - "$root/$(basename "$2")"
    fi
    codesign --verify --deep --strict "$root/$(basename "$2")"

    # Without this, Installer may "upgrade" a copy found elsewhere on the disk instead.
    pkgbuild --analyze --root "$root" "$work/$1.plist"
    plutil -replace 0.BundleIsRelocatable -bool NO "$work/$1.plist"
    pkgbuild --root "$root" --component-plist "$work/$1.plist" --identifier "com.cortexiaaudio.cortexia.$1" \
             --version "$version" --install-location "$3" "$work/packages/$1.pkg"
}

component vst3 VST3/Cortexia.vst3 /Library/Audio/Plug-Ins/VST3
component au AU/Cortexia.component /Library/Audio/Plug-Ins/Components
component app Standalone/Cortexia.app /Applications

out="dist/Cortexia-$version-macOS.pkg"
sign=()
[ -n "${INSTALLER_IDENTITY:-}" ] && sign=(--sign "$INSTALLER_IDENTITY" --timestamp)
productbuild --distribution packaging/macos/distribution.xml --package-path "$work/packages" \
             ${sign[@]+"${sign[@]}"} "$out"

if [ -n "${APPLE_ID:-}" ]; then
    xcrun notarytool submit "$out" --wait \
        --apple-id "$APPLE_ID" --team-id "$APPLE_TEAM_ID" --password "$APPLE_APP_PASSWORD"
    xcrun stapler staple "$out"
fi
echo "$out"
