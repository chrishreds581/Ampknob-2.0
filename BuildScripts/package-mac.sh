#!/bin/bash
# Makes dist/NAM-KNOB-PRO-X-Mac.dmg. Signs and notarises when the SIGN_* and NOTARY_* variables are set, otherwise signs ad hoc.
set -euo pipefail
cd "$(dirname "$0")/.."
A=build/NamKnobProX_artefacts/Release; N="NAM KNOB PRO X"; V=$(sed -n 's/^project(NamKnobProX VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt); W=build/pkg; rm -rf "$W" dist; mkdir -p "$W/parts" "$W/dmg" dist
ENT=$(find build -name '*.entitlements' | grep -i standalone | head -1 || true)
for B in "$A/VST3/$N.vst3" "$A/AU/$N.component" "$A/Standalone/$N.app"; do
  E=(); [[ "$B" == *.app && -n "$ENT" ]] && E=(--entitlements "$ENT")
  if [ -n "${SIGN_APP:-}" ]; then codesign --force --deep --timestamp --options runtime ${E[@]+"${E[@]}"} -s "$SIGN_APP" "$B"; else codesign --force --deep ${E[@]+"${E[@]}"} -s - "$B"; fi
  codesign --verify --deep --strict "$B"
done
part() { local R="$W/root-$1"; mkdir -p "$R"; cp -R "$2" "$R/"; pkgbuild --analyze --root "$R" "$W/$1.plist" >/dev/null; /usr/libexec/PlistBuddy -c "Delete :0:BundleIsRelocatable" "$W/$1.plist" 2>/dev/null || true; /usr/libexec/PlistBuddy -c "Add :0:BundleIsRelocatable bool false" "$W/$1.plist"; pkgbuild --root "$R" --component-plist "$W/$1.plist" --identifier "com.vfxa.namknobprox.$1" --version "$V" --install-location "$3" "$W/parts/$1.pkg"; }
part vst3 "$A/VST3/$N.vst3" /Library/Audio/Plug-Ins/VST3
part au "$A/AU/$N.component" /Library/Audio/Plug-Ins/Components
part app "$A/Standalone/$N.app" /Applications
cat > "$W/dist.xml" <<X
<?xml version="1.0"?><installer-gui-script minSpecVersion="2"><title>$N $V</title><options customize="always" hostArchitectures="arm64,x86_64" require-scripts="false"/><volume-check><allowed-os-versions><os-version min="10.15"/></allowed-os-versions></volume-check>
<choices-outline><line choice="vst3"/><line choice="au"/><line choice="app"/></choices-outline>
<choice id="vst3" title="VST3 plugin"><pkg-ref id="com.vfxa.namknobprox.vst3"/></choice><choice id="au" title="Audio Unit plugin"><pkg-ref id="com.vfxa.namknobprox.au"/></choice><choice id="app" title="Standalone app"><pkg-ref id="com.vfxa.namknobprox.app"/></choice>
<pkg-ref id="com.vfxa.namknobprox.vst3">vst3.pkg</pkg-ref><pkg-ref id="com.vfxa.namknobprox.au">au.pkg</pkg-ref><pkg-ref id="com.vfxa.namknobprox.app">app.pkg</pkg-ref></installer-gui-script>
X
S=(); [ -n "${SIGN_PKG:-}" ] && S=(--sign "$SIGN_PKG")
productbuild --distribution "$W/dist.xml" --package-path "$W/parts" ${S[@]+"${S[@]}"} "$W/dmg/Install $N.pkg"
cp Documentation/UserManual.md "$W/dmg/User Manual.txt"; cp Documentation/INSTALL.md "$W/dmg/Read me first.txt"
for T in 1 2 3 4 5; do hdiutil create -volname "$N" -srcfolder "$W/dmg" -ov -format UDZO dist/NAM-KNOB-PRO-X-Mac.dmg && break; [ "$T" = 5 ] && exit 1; sleep 8; done   # "resource busy" is common on build machines
if [ -n "${SIGN_APP:-}" ] && [ -n "${NOTARY_USER:-}" ]; then codesign -s "$SIGN_APP" --timestamp dist/NAM-KNOB-PRO-X-Mac.dmg; xcrun notarytool submit dist/NAM-KNOB-PRO-X-Mac.dmg --apple-id "$NOTARY_USER" --password "$NOTARY_PASSWORD" --team-id "$NOTARY_TEAM" --wait; xcrun stapler staple dist/NAM-KNOB-PRO-X-Mac.dmg; fi
