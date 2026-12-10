// Lectura y comprobacion del archivo de actualizaciones.
//
// El archivo (manifiesto) es un JSON plano firmado. La firma se comprueba
// sobre los bytes tal cual llegan, antes de leer nada de su contenido.
#pragma once
#include <string>

namespace correo {

struct UpdateManifest {
  std::string version;  // "1.1.0"
  std::string url;      // https://... del instalador
  std::string sha256;   // hexadecimal minusculas, 64 caracteres
  long long size = 0;   // tamano exacto del instalador en bytes
  std::string notas;    // texto corto para mostrar (opcional)
};

// Lee el manifiesto. Devuelve false y explica el motivo si algo no cuadra.
bool parseUpdateManifest(const std::string& json, UpdateManifest& out, std::string& err);

// Compara dos versiones numericas con puntos: <0 si a es menor, 0 igual, >0 mayor.
int compareVersions(const std::string& a, const std::string& b);

// "https" obligatorio; devuelve false si el esquema no es https.
bool urlIsHttps(const std::string& url);
// Host en minusculas sin puerto, o cadena vacia si la direccion no sirve.
std::string urlHost(const std::string& url);

bool isHexSha256(const std::string& s);

}  // namespace correo
