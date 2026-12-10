// SHA-256 propio, sin dependencias: sirve igual en Windows y en las pruebas.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace correo {

class Sha256 {
 public:
  Sha256();
  void update(const void* data, size_t len);
  // Cierra el calculo y devuelve el hash en hexadecimal minusculas.
  std::string hexDigest();

 private:
  void transform(const uint8_t* block);
  uint32_t h_[8];
  uint64_t total_;
  uint8_t buf_[64];
  size_t buflen_;
  bool done_;
};

std::string sha256Hex(const std::string& data);
// Hash de un archivo. En Windows el camino se toma como UTF-8.
bool sha256FileHex(const std::string& path, std::string& hex, std::string& err);

}  // namespace correo
