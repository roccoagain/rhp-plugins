#!/bin/bash
# Makes the macOS installer, build/RHP-Plugins-macOS-<version>.pkg. .github/workflows/macos.yml runs it.
# Usage: Installer/macos.sh <version> <folder with Clutch, Damper and Telemetry, each as .component and .vst3>
# It installs for the current user, so no password is needed. The Audio Units go where install.sh puts them, so the two replace each other.
# The plugins are only signed "ad-hoc": without an Apple Developer membership macOS warns about the installer.
set -e
VERSION="${1:?Give a version, such as 1.0.0}"; BUILT="$(cd "${2:?Give the folder with the built plugins}" && pwd)"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; mkdir -p "$ROOT/build"
WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
# Packages only take numbers, so a development build is 0.
NUMBER="$VERSION"; [[ "$NUMBER" =~ ^[0-9.]+$ ]] || NUMBER=0
CHOICES=; LINES=

for NAME in Damper Clutch Telemetry; do
    ID="$(echo "$NAME" | tr '[:upper:]' '[:lower:]')"; REFS=; PKGS=
    # Each format is a package of its own, and one choice in the installer covers both.
    for EXT in component vst3; do
        case "$EXT" in component) KEY="$ID"; TO=Components ;; vst3) KEY="$ID.vst3"; TO=VST3 ;; esac
        PKG="com.righthalfplane.$KEY.pkg"; PLUGIN="$WORK/$KEY/$NAME.$EXT"
        mkdir "$WORK/$KEY"; ditto "$BUILT/$NAME.$EXT" "$PLUGIN"
        mkdir -p "$PLUGIN/Contents/Resources"
        cp "$ROOT/LICENSE" "$PLUGIN/Contents/Resources/License.txt"
        cp "$ROOT/Common/UI/Fonts/OFL.txt" "$PLUGIN/Contents/Resources/Font license.txt"
        # Last, because it covers the files above.
        codesign --force --sign - "$PLUGIN"; codesign --verify --strict "$PLUGIN"
        # Always into the plug-ins folders, even if a copy is elsewhere, and always replacing what is there.
        pkgbuild --quiet --analyze --root "$WORK/$KEY" "$WORK/$KEY.plist"
        plutil -replace 0.BundleIsRelocatable -bool NO "$WORK/$KEY.plist"
        plutil -replace 0.BundleIsVersionChecked -bool NO "$WORK/$KEY.plist"
        pkgbuild --quiet --root "$WORK/$KEY" --component-plist "$WORK/$KEY.plist" --identifier "$PKG" --version "$NUMBER" \
            --install-location "/Library/Audio/Plug-Ins/$TO" "$WORK/$KEY.pkg"
        REFS+="<pkg-ref id=\"$PKG\"/>"
        PKGS+="<pkg-ref id=\"$PKG\" version=\"$NUMBER\">$KEY.pkg</pkg-ref>"
    done
    LINES+="<line choice=\"$ID\"/>"
    CHOICES+="<choice id=\"$ID\" title=\"$NAME\">$REFS</choice>$PKGS"
done

# The oldest macOS comes from the plugins themselves.
MACOS="$(plutil -extract LSMinimumSystemVersion raw "$BUILT/Damper.component/Contents/Info.plist" 2>/dev/null \
    || xcrun vtool -show-build "$BUILT/Damper.component/Contents/MacOS/Damper" | awk '/minos/ { print $2; exit }')"
cat > "$WORK/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Right Half-Plane plugins</title>
    <options customize="allow" require-scripts="false" hostArchitectures="arm64"/>
    <domains enable_anywhere="false" enable_currentUserHome="true" enable_localSystem="false"/>
    <volume-check><allowed-os-versions><os-version min="$MACOS"/></allowed-os-versions></volume-check>
    <choices-outline>$LINES</choices-outline>
    $CHOICES
</installer-gui-script>
XML
OUT="$ROOT/build/RHP-Plugins-macOS-$VERSION.pkg"
productbuild --quiet --distribution "$WORK/distribution.xml" --package-path "$WORK" "$OUT"
echo "$OUT"
