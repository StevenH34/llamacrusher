#!/bin/bash
# Builds an Apple Silicon (arm64) Release and wraps it in a macOS installer package.
#
#   scripts/package.sh
#
# Signing and notarisation are driven by environment variables; without them the bundles are
# ad-hoc signed, which is fine for local use but not for distribution.
#
#   LLAMA_SIGN_IDENTITY       "Developer ID Application: ..." used for the plug-in bundles
#   LLAMA_INSTALLER_IDENTITY  "Developer ID Installer: ..."   used for the .pkg
#   LLAMA_NOTARY_PROFILE      keychain profile created with `xcrun notarytool store-credentials`
#
# Output: dist/LlamaCrusher-<version>-macOS.pkg and a .sha256 next to it.
set -euo pipefail

cd "$(dirname "$0")/.."
ROOT="$PWD"
BUILD="$ROOT/build-release"
STAGE="$BUILD/stage"
DIST="$ROOT/dist"

step() { printf "\n==> %s\n" "$*"; }

step "Compliance check (source tree)"
scripts/compliance_check.sh

step "Configure and build (Release, arm64)"
cmake -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DLLAMA_COPY_AFTER_BUILD=OFF \
      > "$BUILD.configure.log"
cmake --build "$BUILD" --config Release -j "$(sysctl -n hw.ncpu)" > "$BUILD.build.log"

VERSION=$(grep -E "^project\(LLAMA_CRUSHER VERSION" CMakeLists.txt | sed -E 's/.*VERSION ([0-9.]+).*/\1/')
ART="$BUILD/LlamaCrusher_artefacts/Release"
AU="$ART/AU/LlamaCrusher.component"
VST3="$ART/VST3/LlamaCrusher.vst3"
APP="$ART/Standalone/LlamaCrusher.app"

step "Unit tests"
"$BUILD/LlamaCrusherTests_artefacts/Release/LlamaCrusherTests" | tail -1

step "Architecture check"
for bundle in "$AU" "$VST3" "$APP"; do
    archs=$(lipo -archs "$bundle/Contents/MacOS/LlamaCrusher")
    echo "  $(basename "$bundle"): $archs"
    [ "$archs" = "arm64" ] || { echo "expected arm64 only"; exit 1; }
done

step "Compliance check (bundles)"
scripts/compliance_check.sh "$ART"

step "Code signing"
IDENTITY="${LLAMA_SIGN_IDENTITY:--}"
for bundle in "$AU" "$VST3" "$APP"; do
    if [ "$IDENTITY" = "-" ]; then
        codesign --force --sign - "$bundle"
    else
        codesign --force --options runtime --timestamp --sign "$IDENTITY" "$bundle"
    fi
    codesign --verify --strict "$bundle"
done
[ "$IDENTITY" = "-" ] && echo "  ad-hoc signed (set LLAMA_SIGN_IDENTITY for distribution)" || echo "  signed with $IDENTITY"

step "Installer packages"
rm -rf "$STAGE" && mkdir -p "$STAGE"/{au,vst3,app} "$STAGE/pkgs" "$DIST"
ditto "$AU"   "$STAGE/au/LlamaCrusher.component"
ditto "$VST3" "$STAGE/vst3/LlamaCrusher.vst3"
ditto "$APP"  "$STAGE/app/LlamaCrusher.app"

component_pkg() {   # name, root, install location
    local plist="$STAGE/$1.plist"
    pkgbuild --analyze --root "$2" "$plist" > /dev/null
    # Install exactly where stated, even if a copy of the bundle exists somewhere else.
    /usr/libexec/PlistBuddy -c "Delete :0:BundleIsRelocatable" "$plist" 2> /dev/null || true
    /usr/libexec/PlistBuddy -c "Add :0:BundleIsRelocatable bool false" "$plist"
    pkgbuild --root "$2" --component-plist "$plist" --install-location "$3" \
             --identifier "io.github.stevenh34.llamacrusher.$1" --version "$VERSION" \
             "$STAGE/pkgs/LlamaCrusher-$1.pkg" > /dev/null
    echo "  LlamaCrusher-$1.pkg -> $3"
}

component_pkg au   "$STAGE/au"   "/Library/Audio/Plug-Ins/Components"
component_pkg vst3 "$STAGE/vst3" "/Library/Audio/Plug-Ins/VST3"
component_pkg app  "$STAGE/app"  "/Applications"

sed "s/@VERSION@/$VERSION/g" packaging/distribution.xml > "$STAGE/distribution.xml"
PKG="$DIST/LlamaCrusher-$VERSION-macOS.pkg"
rm -f "$PKG"
productbuild --distribution "$STAGE/distribution.xml" --package-path "$STAGE/pkgs" \
             --resources packaging/resources "$STAGE/unsigned.pkg" > /dev/null

if [ -n "${LLAMA_INSTALLER_IDENTITY:-}" ]; then
    productsign --sign "$LLAMA_INSTALLER_IDENTITY" --timestamp "$STAGE/unsigned.pkg" "$PKG" > /dev/null
    echo "  installer signed with $LLAMA_INSTALLER_IDENTITY"
else
    mv "$STAGE/unsigned.pkg" "$PKG"
    echo "  installer unsigned (set LLAMA_INSTALLER_IDENTITY for distribution)"
fi

if [ -n "${LLAMA_NOTARY_PROFILE:-}" ]; then
    step "Notarisation"
    xcrun notarytool submit "$PKG" --keychain-profile "$LLAMA_NOTARY_PROFILE" --wait
    xcrun stapler staple "$PKG"
fi

( cd "$DIST" && shasum -a 256 "$(basename "$PKG")" > "$(basename "$PKG").sha256" )
step "Done"
echo "  $PKG"
cat "$PKG.sha256"
