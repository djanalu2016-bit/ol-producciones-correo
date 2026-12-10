// Cliente SMTP para enviar correo (TLS directo o STARTTLS, AUTH PLAIN/LOGIN).
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "stream.h"

namespace correo {

class SmtpClient {
 public:
  SmtpClient(const std::string& host, int port, bool implicitTls, bool startTls,
             const std::string& user, const std::string& password, int timeoutMs = 45000);
  ~SmtpClient();

  bool connect(std::string& err);
  bool auth(std::string& err);
  bool sendMail(const std::string& from, const std::vector<std::string>& recipients,
                const std::string& message, std::string& err);
  void close();
  const std::string& lastError() const { return lastError_; }

 private:
  bool readReply(int& code, std::string& text, std::string& err);
  bool command(const std::string& cmd, int expect, std::string& err);
  bool writeRaw(const std::string& data, std::string& err);

  std::string host_, user_, password_, lastError_;
  int port_, timeoutMs_;
  bool implicitTls_, startTls_;
  Socket sock_;
  std::unique_ptr<Stream> stream_;
  std::string buf_;
};

}  // namespace correo
