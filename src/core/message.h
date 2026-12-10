// Lectura y construccion de mensajes MIME.
#pragma once
#include <string>
#include <vector>

#include "imap.h"

namespace correo {

struct ParsedMessage {
  std::string subject;
  std::string fromName;
  std::string fromAddr;
  std::string toText;
  std::string ccText;
  std::string dateText;
  std::string bodyText;  // texto legible UTF-8 (desde text/plain o convertido del HTML)
  std::string bodyHtml;
  std::vector<AttachmentInfo> attachments;
  std::string rawHeaders;
};

// Parsea un mensaje completo (RFC 822). Devuelve false solo si no hay nada legible.
bool parseMessage(const std::string& raw, ParsedMessage& out, std::string& err);

struct OutgoingAttachment {
  std::string filename;
  std::string contentType;
  std::string data;
};

struct OutgoingMessage {
  std::string fromName;
  std::string fromAddr;
  std::string to;        // lista separada por comas
  std::string cc;
  std::string subject;
  std::string bodyText;
  std::string inReplyTo;
  std::string references;
  std::vector<OutgoingAttachment> attachments;
};

// Construye el mensaje listo para SMTP (con saltos CRLF y adjuntos en base64).
std::string buildMimeMessage(const OutgoingMessage& m);

// Divide una lista de direcciones "Nombre <a@b>, c@d" en elementos.
std::vector<std::string> parseAddressList(const std::string& s);

}  // namespace correo
