#include "stream.h"

namespace correo {

namespace {
class PlainStream : public Stream {
 public:
  explicit PlainStream(Socket&& s) : sock_(std::move(s)) {}
  int read(char* buf, int len) override {
    int n = sock_.readSome(buf, len);
    if (n < 0) err_ = "Se corto la conexion con el servidor.";
    return n;
  }
  bool write(const char* buf, size_t len) override { return sock_.writeAll(buf, len, err_); }
  void close() override { sock_.close(); }
  const std::string& error() const override { return err_; }
  bool ok() const override { return sock_.valid() && err_.empty(); }

 private:
  Socket sock_;
  std::string err_;
};
}  // namespace

std::unique_ptr<Stream> makePlainStream(Socket&& sock) {
  return std::unique_ptr<Stream>(new PlainStream(std::move(sock)));
}

}  // namespace correo
