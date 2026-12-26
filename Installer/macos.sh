#!/bin/bash
# Makes the macOS installer, build/RHP-Plugins-macOS-<version>.pkg. .github/workflows/macos.yml runs it.
# Usage: Installer/macos.sh <version> <folder with Clutch.component, Damper.component and Telemetry.component>
# It installs for the current user, where install.sh does, so the two replace each other and no password is needed.
# The plugins are only signed "ad-hoc": without an Apple Developer membership macOS warns about the installer.
set -e
VERSION="${1:?Give a version, such as 1.0.0}"; BUILT="$(cd "${2:?Give the folder with the built plugins}" && pwd)"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; mkdir -p "$ROOT/build"
WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
# Packages only take numbers, so a development build is 0.
NUMBER="$VERSION"; [[ "$NUMBER" =~ ^[0-9.]+$ ]] || NUMBER=0
CHOICES=; LINES=

for NAME in Damper Clutch Telemetry; do
    ID="$(echo "$NAME" | tr '[:upper:]' '[:lower:]')"; PKG="com.righthalfplane.$ID.pkg"; PLUGIN="$WORK/$ID/$NAME.component"
    mkdir "$WORK/$ID"; ditto "$BUILT/$NAME.component" "$PLUGIN"
    mkdir -p "$PLUGIN/Contents/Resources"
    cp "$ROOT/LICENSE" "$PLUGIN/Contents/Resources/License.txt"
    cp "$ROOT/Common/UI/Fonts/OFL.txt" "$PLUGIN/Contents/Resources/Font license.txt"
    # Last, because it covers the files above.
    codesign --force --sign - "$PLUGIN"; codesign --verify --strict "$PLUGIN"
    # Always into the plug-ins folder, even if a copy is elsewhere, and always replacing what is there.
    pkgbuild --quiet --analyze --root "$WORK/$ID" "$WORK/$ID.plist"
    plutil -replace 0.BundleIsRelocatable -bool NO "$WORK/$ID.plist"
    plutil -replace 0.BundleIsVersionChecked -bool NO "$WORK/$ID.plist"
    pkgbuild --quiet --root "$WORK/$ID" --component-plist "$WORK/$ID.plist" --identifier "$PKG" --version "$NUMBER" \
        --install-location /Library/Audio/Plug-Ins/Components "$WORK/$ID.pkg"
    LINES+="<line choice=\"$ID\"/>"
    CHOICES+="<choice id=\"$ID\" title=\"$NAME\"><pkg-ref id=\"$PKG\"/></choice><pkg-ref id=\"$PKG\" version=\"$NUMBER\">$ID.pkg</pkg-ref>"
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
