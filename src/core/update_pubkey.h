// Clave publica que firma el archivo de actualizaciones.
// La privada no esta en este repositorio: se guarda aparte y solo se usa
// para firmar una version nueva (ver tools/actualizaciones.md).
#pragma once
namespace correo {
extern const char* const kUpdatePublicKeyDerBase64;
}
