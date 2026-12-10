// Flujo de bytes sobre TCP, con o sin cifrado TLS.
#pragma once
#include <memory>
#include <string>

#include "net.h"

namespace correo {

class Stream {
 public:
  virtual ~Stream() {}
  virtual int read(char* buf, int len) = 0;   // >0, 0 cerrado, -1 error
  virtual bool write(const char* buf, size_t len) = 0;
  virtual void close() = 0;
  virtual const std::string& error() const = 0;
  virtual bool ok() const = 0;
};

std::unique_ptr<Stream> makePlainStream(Socket&& sock);
// Cifra la conexion ya abierta. Devuelve nullptr y rellena err si falla.
std::unique_ptr<Stream> makeTlsStream(Socket&& sock, const std::string& host, int timeoutMs,
                                      std::string& err);
bool tlsAvailable();

}  // namespace correo
