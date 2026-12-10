#!/bin/sh
# Genera y firma el archivo de actualizaciones.
#
# Uso: tools/make-manifest.sh VERSION INSTALADOR CLAVE_PRIVADA [NOTAS]
#
# Deja actualizaciones.json y actualizaciones.json.sig en el directorio actual.
set -eu

if [ $# -lt 3 ]; then
  echo "Uso: $0 VERSION INSTALADOR CLAVE_PRIVADA [NOTAS]" >&2
  exit 2
fi

VERSION="$1"
INSTALADOR="$2"
CLAVE="$3"
NOTAS="${4:-Version nueva del gestor de correo.}"

if [ ! -f "$INSTALADOR" ]; then
  echo "No existe el instalador: $INSTALADOR" >&2
  exit 1
fi
if [ ! -f "$CLAVE" ]; then
  echo "No existe la clave privada: $CLAVE" >&2
  exit 1
fi

TAMANO=$(wc -c < "$INSTALADOR" | tr -d ' ')
HASH=$(sha256sum "$INSTALADOR" | cut -d' ' -f1)
NOMBRE=$(basename "$INSTALADOR")
URL="https://github.com/djanalu2016-bit/ol-producciones-correo/releases/latest/download/$NOMBRE"

# JSON en una sola linea, sin espacios de mas. El orden de los campos es fijo.
printf '{"version":"%s","url":"%s","sha256":"%s","size":%s,"notas":"%s"}\n' \
  "$VERSION" "$URL" "$HASH" "$TAMANO" "$NOTAS" > actualizaciones.json

openssl dgst -sha256 -sign "$CLAVE" -out /tmp/actualizaciones.sig.bin actualizaciones.json
base64 -w0 /tmp/actualizaciones.sig.bin > actualizaciones.json.sig
rm -f /tmp/actualizaciones.sig.bin

echo "Listo:"
echo "  version:   $VERSION"
echo "  instalador: $NOMBRE ($TAMANO bytes)"
echo "  sha256:    $HASH"
echo "  archivos:  actualizaciones.json y actualizaciones.json.sig"
