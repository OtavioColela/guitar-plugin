#!/bin/bash
# Gera o instalador .pkg do macOS com VST3, Audio Unit e o app Standalone.
# Uso: scripts/make_macos_pkg.sh <pasta de artefatos Release> <versão> <saída.pkg>
set -euo pipefail

ART="$1"          # ex.: build/GuitarPlugin_artefacts/Release
VERSION="$2"
OUT="$3"
ID="com.guitarplugindev.guitarplugin"
NAME="Guitar Plugin"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

# Monta um pacote de componente para um bundle, sem "relocação" (o macOS instalaria
# por cima de uma cópia antiga encontrada em outro lugar, em vez do destino certo).
component() {   # <bundle> <destino> <sufixo do id> [pasta de scripts]
    local src="$1" dest="$2" suffix="$3" scripts="${4:-}"
    local root="$WORK/root-$suffix"
    mkdir -p "$root"
    cp -R "$src" "$root/"
    # Assinatura ad-hoc (sem conta Apple): exigida para rodar em Apple Silicon.
    # Trocar "-" pelo certificado "Developer ID Application" quando houver conta Apple Developer.
    codesign --force --deep --sign "${CODESIGN_ID:--}" "$root/$(basename "$src")"
    pkgbuild --analyze --root "$root" "$WORK/$suffix.plist" >/dev/null
    local args=(--root "$root" --install-location "$dest" --identifier "$ID.$suffix" --version "$VERSION")
    # Nem todo bundle é reconhecido pelo analisador (ex.: .vst3); só ajusta quando aparece.
    if /usr/libexec/PlistBuddy -c "Print :0:BundleIsRelocatable" "$WORK/$suffix.plist" >/dev/null 2>&1; then
        /usr/libexec/PlistBuddy -c "Set :0:BundleIsRelocatable false" "$WORK/$suffix.plist"
        args+=(--component-plist "$WORK/$suffix.plist")
    fi
    [ -n "$scripts" ] && args+=(--scripts "$scripts")
    pkgbuild "${args[@]}" "$WORK/pkgs/GuitarPlugin-$suffix.pkg"
}

mkdir -p "$WORK/pkgs" "$WORK/au-scripts"

# Depois de instalar o AU, reinicia o registro de Audio Units para o Logic/GarageBand
# enxergarem o plugin sem precisar reiniciar o Mac.
cat > "$WORK/au-scripts/postinstall" <<'EOF'
#!/bin/bash
killall -9 AudioComponentRegistrar 2>/dev/null || true
exit 0
EOF
chmod +x "$WORK/au-scripts/postinstall"

component "$ART/VST3/$NAME.vst3"        "/Library/Audio/Plug-Ins/VST3"       vst3
component "$ART/AU/$NAME.component"     "/Library/Audio/Plug-Ins/Components" au "$WORK/au-scripts"
component "$ART/Standalone/$NAME.app"   "/Applications"                      app

cat > "$WORK/distribution.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>$NAME $VERSION</title>
    <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <domains enable_localSystem="true"/>
    <os-version min="11.0"/>
    <choices-outline>
        <line choice="vst3"/>
        <line choice="au"/>
        <line choice="app"/>
    </choices-outline>
    <choice id="vst3" title="VST3" description="Para Ableton Live, Cubase, Reaper, Studio One, FL Studio e outras DAWs.">
        <pkg-ref id="$ID.vst3"/>
    </choice>
    <choice id="au" title="Audio Unit" description="Para Logic Pro, GarageBand e MainStage.">
        <pkg-ref id="$ID.au"/>
    </choice>
    <choice id="app" title="App Standalone" description="Abre sem DAW: conecte a guitarra na interface de áudio e toque.">
        <pkg-ref id="$ID.app"/>
    </choice>
    <pkg-ref id="$ID.vst3" version="$VERSION">GuitarPlugin-vst3.pkg</pkg-ref>
    <pkg-ref id="$ID.au"   version="$VERSION">GuitarPlugin-au.pkg</pkg-ref>
    <pkg-ref id="$ID.app"  version="$VERSION">GuitarPlugin-app.pkg</pkg-ref>
</installer-gui-script>
EOF

productbuild --distribution "$WORK/distribution.xml" --package-path "$WORK/pkgs" "$OUT"
echo "Instalador gerado: $OUT"
