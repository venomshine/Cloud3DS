#!/bin/sh
# Empaqueta i3DS.cia a partir de i3DS.elf (compila antes con make).
# Necesita bannertool y makerom (rutas por variables si no están en el PATH).
set -e
cd "$(dirname "$0")/.."
BANNERTOOL=${BANNERTOOL:-bannertool}
MAKEROM=${MAKEROM:-makerom}
VER=$(sed -n 's/^#define APP_VERSION *"\(.*\)"/\1/p' source/app.h)
MAJ=$(echo "$VER" | cut -d. -f1); MIN=$(echo "$VER" | cut -d. -f2); PAT=$(echo "$VER" | cut -d. -f3)
NUM=$(( (MAJ << 10) | (MIN << 4) | PAT ))
mkdir -p build
"$BANNERTOOL" makebanner -i cia/banner.png -a cia/banner.wav -o build/banner.bnr >/dev/null
"$BANNERTOOL" makesmdh -s "i3DS" -l "i3DS" -p "VENOMSHiNE" -i cia/icon.png -o build/icon.icn >/dev/null
"$MAKEROM" -f cia -o i3DS.cia -elf i3DS.elf -rsf cia/i3ds.rsf -icon build/icon.icn \
	-banner build/banner.bnr -exefslogo -target t -ver "$NUM"
echo "i3DS.cia v$VER (-ver $NUM)"
# lista de SHA-256 para la release: la app la usa para comprobar las actualizaciones
sha256sum i3DS.cia i3DS.3dsx > i3DS.sha256
# copias con el nombre de antes: las versiones hasta la 1.3.0 solo buscan Cloud3DS.* en la release
cp i3DS.cia Cloud3DS.cia
cp i3DS.3dsx Cloud3DS.3dsx
sha256sum Cloud3DS.cia Cloud3DS.3dsx > Cloud3DS.sha256
echo "i3DS.* y Cloud3DS.* (sube los seis a la release; los Cloud3DS.* son para que las versiones de antes se actualicen)"
