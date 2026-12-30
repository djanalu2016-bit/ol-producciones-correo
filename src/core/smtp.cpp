#include <cstdlib>
#include "smtp.h"
#include "oauth.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "util.h"

namespace correo {

SmtpClient::SmtpClient(const std::string& host, int port, bool implicitTls, bool startTls,
                       const std::string& user, const std::string& password, int timeoutMs)
    : host_(host), user_(user), password_(password), port_(port), timeoutMs_(timeoutMs),
      implicitTls_(implicitTls), startTls_(startTls) {}

SmtpClient::~SmtpClient() { close(); }

void SmtpClient::close() {
  if (stream_) {
    stream_->write("QUIT\r\n", 6);
    stream_->close();
    stream_.reset();
  }
  sock_.close();
}

bool SmtpClient::writeRaw(const std::string& data, std::string& err) {
  if (!stream_ || !stream_->write(data.data(), data.size())) {
    err = stream_ ? stream_->error() : "Sin conexion con el servidor de salida.";
    if (err.empty()) err = "No se pudo enviar al servidor de salida.";
    return false;
  }
  return true;
}

bool SmtpClient::readReply(int& code, std::string& text, std::string& err) {
  code = 0;
  text.clear();
  while (true) {
    std::string line;
    while (true) {
      size_t p = buf_.find('\n');
      if (p != std::string::npos) {
        line = buf_.substr(0, p + 1);
        buf_.erase(0, p + 1);
        break;
      }
      char tmp[4096];
      int n = stream_ ? stream_->read(tmp, sizeof tmp) : -1;
      if (n <= 0) {
        err = "El servidor de salida cerro la conexion.";
        return false;
      }
      buf_.append(tmp, (size_t)n);
    }
    if (!line.empty() && line.back() == '\n') line.pop_back();
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.size() < 3) { err = "Respuesta invalida del servidor de salida."; return false; }
    int c = atoi(line.substr(0, 3).c_str());
    if (text.empty()) code = c;
    if (line.size() > 4) text += line.substr(4) + "\n";
    if (line.size() > 3 && line[3] == ' ') break;
  }
  return true;
}

bool SmtpClient::command(const std::string& cmd, int expect, std::string& err) {
  if (!writeRaw(cmd + "\r\n", err)) return false;
  int code = 0;
  std::string text;
  if (!readReply(code, text, err)) return false;
  if (code != expect) {
    err = text.empty() ? ("El servidor respondio " + std::to_string(code)) : trim(text);
    return false;
  }
  return true;
}

bool SmtpClient::connect(std::string& err) {
  std::string e;
  if (!Socket::globalInit(e)) { err = e; return false; }
  if (!sock_.connectTo(host_, port_, timeoutMs_, err)) return false;
  if (implicitTls_) {
    if (!tlsAvailable()) { err = "Esta version no tiene cifrado TLS disponible."; return false; }
    stream_ = makeTlsStream(std::move(sock_), host_, timeoutMs_, err);
    if (!stream_) return false;
  } else {
    stream_ = makePlainStream(std::move(sock_));
  }
  buf_.clear();
  int code = 0;
  std::string text;
  if (!readReply(code, text, err)) return false;
  if (code != 220) {
    err = "El servidor de salida no acepta la conexion: " + trim(text);
    return false;
  }
  if (!command("EHLO correo-ol", 250, err)) return false;
  if (!implicitTls_ && startTls_) {
    if (!command("STARTTLS", 220, err)) return false;
    stream_ = makeTlsStream(std::move(sock_), host_, timeoutMs_, err);
    if (!stream_) return false;
    buf_.clear();
    if (!command("EHLO correo-ol", 250, err)) return false;
  }
  return true;
}

bool SmtpClient::auth(std::string& err) {
  if (user_.empty()) return true;
  const std::string kOauthPrefix = "oauth2:";
  if (password_.compare(0, kOauthPrefix.size(), kOauthPrefix) == 0) {
    std::string token = password_.substr(kOauthPrefix.size());
    if (!writeRaw("AUTH XOAUTH2 " + oauthXoauth2(user_, token) + "\r\n", err)) return false;
    int codigo = 0;
    std::string texto;
    if (!readReply(codigo, texto, err)) return false;
    if (codigo != 235) {
      err = "Google no acepto el permiso de la cuenta. Hay que volver a entrar con Google.";
      return false;
    }
    return true;
  }
  if (!implicitTls_ && !startTls_) {
    err = "El servidor de salida no usa cifrado; no se manda la contrasena por una conexion abierta.";
    return false;
  }
  std::string payload = std::string(1, '\0') + user_ + std::string(1, '\0') + password_;
  if (!writeRaw("AUTH PLAIN " + base64Encode(payload) + "\r\n", err)) return false;
  int code = 0;
  std::string text;
  if (!readReply(code, text, err)) return false;
  if (code == 235) return true;
  if (!writeRaw("AUTH LOGIN\r\n", err)) return false;
  if (!readReply(code, text, err)) return false;
  if (code != 334) {
    err = "El servidor rechazo el usuario o la contrasena: " + trim(text);
    return false;
  }
  if (!writeRaw(base64Encode(user_) + "\r\n", err)) return false;
  if (!readReply(code, text, err)) return false;
  if (code != 334) {
    err = "El servidor rechazo el usuario: " + trim(text);
    return false;
  }
  if (!writeRaw(base64Encode(password_) + "\r\n", err)) return false;
  if (!readReply(code, text, err)) return false;
  if (code != 235) {
    err = "El servidor rechazo la contrasena: " + trim(text);
    return false;
  }
  return true;
}

bool SmtpClient::sendMail(const std::string& from, const std::vector<std::string>& recipients,
                          const std::string& message, std::string& err) {
  if (!command("MAIL FROM:<" + from + ">", 250, err)) return false;
  for (const auto& r : recipients) {
    if (!command("RCPT TO:<" + r + ">", 250, err)) return false;
  }
  if (!command("DATA", 354, err)) return false;
  std::string data;
  data.reserve(message.size() + 16);
  bool lineStart = true;
  for (char c : message) {
    if (lineStart && c == '.') data.push_back('.');
    data.push_back(c);
    lineStart = (c == '\n');
  }
  if (data.size() < 2 || data.compare(data.size() - 2, 2, "\r\n") != 0) data += "\r\n";
  data += ".\r\n";
  if (!writeRaw(data, err)) return false;
  int code = 0;
  std::string text;
  if (!readReply(code, text, err)) return false;
  if (code != 250) {
    err = "El servidor no acepto el mensaje: " + trim(text);
    return false;
  }
  return true;
}

}  // namespace correo
