// Comprobacion de firma RSA PKCS#1 v1.5 con SHA-256, sin dependencias.
//
// Se usa para validar el archivo de actualizaciones antes de leer nada de su
// contenido. Esta escrito a mano (sin bibliotecas externas) para que la misma
// comprobacion se pueda probar en Windows y en Linux.
#pragma once
#include <string>

namespace correo {

// datos: bytes exactos sobre los que se firmo.
// firma: firma RSA en bytes (tamano = tamano del modulo).
// clavePublicaDer: clave publica en DER (SubjectPublicKeyInfo), como la
//                  escribe "openssl rsa -pubout -outform DER".
bool verificarFirmaRsaSha256(const std::string& datos, const std::string& firma,
                             const std::string& clavePublicaDer, std::string& error);

}  // namespace correo
