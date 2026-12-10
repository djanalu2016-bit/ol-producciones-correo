// TLS con OpenSSL: se usa en la compilacion de pruebas en Linux.
// En Windows la app usa Schannel (stream_tls_schannel.cpp).
#ifdef CORREO_HAVE_OPENSSL

#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>

#include "stream.h"

namespace correo {

namespace {
class OpenSslStream : public Stream {
 public:
  OpenSslStream(Socket&& s, SSL_CTX* ctx, SSL* ssl) : sock_(std::move(s)), ctx_(ctx), ssl_(ssl) {}
  ~OpenSslStream() override { close(); }

  int read(char* buf, int len) override {
    int n = SSL_read(ssl_, buf, len);
    if (n > 0) return n;
    int e = SSL_get_error(ssl_, n);
    if (e == SSL_ERROR_ZERO_RETURN) return 0;
    if (e == SSL_ERROR_SYSCALL && n == 0) return 0;
    err_ = "Error de cifrado al leer: " + std::string(ERR_reason_error_string(ERR_get_error()) ? ERR_reason_error_string(ERR_get_error()) : "desconocido");
    return -1;
  }
  bool write(const char* buf, size_t len) override {
    size_t sent = 0;
    while (sent < len) {
      int n = SSL_write(ssl_, buf + sent, (int)(len - sent));
      if (n <= 0) { err_ = "Error de cifrado al escribir."; return false; }
      sent += (size_t)n;
    }
    return true;
  }
  void close() override {
    if (ssl_) { SSL_shutdown(ssl_); SSL_free(ssl_); ssl_ = nullptr; }
    if (ctx_) { SSL_CTX_free(ctx_); ctx_ = nullptr; }
    sock_.close();
  }
  const std::string& error() const override { return err_; }
  bool ok() const override { return ssl_ != nullptr && err_.empty(); }

 private:
  Socket sock_;
  SSL_CTX* ctx_ = nullptr;
  SSL* ssl_ = nullptr;
  std::string err_;
};
}  // namespace

bool tlsAvailable() { return true; }

std::unique_ptr<Stream> makeTlsStream(Socket&& sock, const std::string& host, int timeoutMs,
                                      std::string& err) {
  (void)timeoutMs;
  SSL_library_init();
  SSL_load_error_strings();
  SSL_CTX* ctx = SSL_CTX_new(TLS_client_method());
  if (!ctx) { err = "No se pudo iniciar TLS."; return nullptr; }
  SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
  SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, nullptr);
  if (SSL_CTX_set_default_verify_paths(ctx) != 1) {
    SSL_CTX_free(ctx);
    err = "No se pudieron cargar los certificados del sistema.";
    return nullptr;
  }
  SSL* ssl = SSL_new(ctx);
  if (!ssl) { SSL_CTX_free(ctx); err = "No se pudo iniciar TLS."; return nullptr; }
  SSL_set_tlsext_host_name(ssl, host.c_str());
  SSL_set1_host(ssl, host.c_str());
  SSL_set_fd(ssl, (int)sock.handle());
  if (SSL_connect(ssl) != 1) {
    long v = SSL_get_verify_result(ssl);
    if (v != X509_V_OK) err = "El certificado del servidor no es valido.";
    else err = "No se pudo establecer la conexion segura.";
    SSL_free(ssl);
    SSL_CTX_free(ctx);
    return nullptr;
  }
  return std::unique_ptr<Stream>(new OpenSslStream(std::move(sock), ctx, ssl));
}

}  // namespace correo

#endif  // CORREO_HAVE_OPENSSL
