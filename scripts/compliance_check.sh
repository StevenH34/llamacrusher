#!/bin/bash
# Release checklist, as a script. Exits non-zero on any violation.
#
#   scripts/compliance_check.sh [build-dir-with-artefacts]
set -u
cd "$(dirname "$0")/.."
fail=0
note() { echo "  - $*"; }
bad()  { printf "  ✗ %b\n" "$*"; fail=1; }

echo "Source tree:"
hits=$(git grep -niE "camel|camelaudio|stCA" -- Source CMakeLists.txt Resources 2>/dev/null)
[ -z "$hits" ] && note "no legacy product names in Source/, Resources/ or CMakeLists.txt" || bad "legacy names found:\n$hits"

hits=$(git grep -nE "CaCr" -- Source | grep -v "^Source/presets/PresetFile\.")
[ -z "$hits" ] && note "legacy fxID only appears in the read-only import code" || bad "legacy fxID outside the importer:\n$hits"

hits=$(git grep -niE "camel" -- tests | grep -v "installedLegacyBank")
[ -z "$hits" ] && note "tests only reference the user's installed legacy bank path" || bad "unexpected legacy references in tests:\n$hits"

tracked=$(git ls-files | grep -iE "\.(fxb|fxp|dmg|pdf)$|skins?/" | grep -v "^tests/fixtures/")
[ -z "$tracked" ] && note "no preset banks, installers, manuals or skins are tracked" || bad "tracked files that must not ship:\n$tracked"

skins="/Library/Application Support/Camel Audio/CamelCrusherData/Skins"
if [ -d "$skins" ] && [ -d Resources ]; then
    theirs=$(find "$skins" -type f -exec shasum -a 256 {} + | awk '{print $1}' | sort -u)
    ours=$(find Resources -type f -exec shasum -a 256 {} + | awk '{print $1}' | sort -u)
    common=$(comm -12 <(echo "$theirs") <(echo "$ours"))
    [ -z "$common" ] && note "no file in Resources/ matches an installed legacy skin file" || bad "Resources/ contains legacy skin files"
else
    note "no Resources/ folder or no installed legacy skins to compare (artwork is drawn in code)"
fi

build="${1:-}"
if [ -n "$build" ]; then
    echo "Built bundles in $build:"
    for b in $(find "$build" -maxdepth 4 \( -name "*.component" -o -name "*.vst3" -o -name "*.app" \) -type d); do
        id=$(/usr/libexec/PlistBuddy -c "Print :CFBundleIdentifier" "$b/Contents/Info.plist" 2>/dev/null)
        [[ "$id" == io.github.stevenh34.llamacrusher* ]] && note "$(basename "$b"): $id" || bad "$(basename "$b") has bundle id '$id'"
        extra=$(find "$b" -type f | grep -viE "/Contents/(MacOS/|Info\.plist|PkgInfo|_CodeSignature/|Resources/moduleinfo\.json|Resources/.*\.rsrc|Resources/RecentFilesMenuTemplate\.nib|CodeResources)")
        [ -z "$extra" ] && note "$(basename "$b"): contains only code and metadata" || bad "$(basename "$b") contains unexpected files:\n$extra"
        strings "$b/Contents/MacOS/"* 2>/dev/null | grep -qiE "camel ?audio|camelcrusher" && bad "$(basename "$b") binary mentions the legacy product" || true
    done
fi

[ $fail -eq 0 ] && echo "COMPLIANCE OK" || echo "COMPLIANCE FAILED"
exit $fail
