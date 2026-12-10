#include <cstdlib>
#include "message.h"

#include <algorithm>
#include <cstring>

#include "util.h"

namespace correo {
namespace {

struct Header {
  std::string name;
  std::string value;
};

std::vector<Header> parseHeaders(const std::string& block) {
  std::vector<Header> out;
  std::string cur;
  for (size_t i = 0; i <= block.size(); i++) {
    if (i == block.size() || block[i] == '\n') {
      if (!cur.empty() && cur.back() == '\r') cur.pop_back();
      if (!cur.empty() && (cur[0] == ' ' || cur[0] == '\t')) {
        if (!out.empty()) out.back().value += " " + trim(cur);
      } else {
        size_t colon = cur.find(':');
        if (colon != std::string::npos) {
          Header h;
          h.name = toLower(trim(cur.substr(0, colon)));
          h.value = trim(cur.substr(colon + 1));
          out.push_back(h);
        }
      }
      cur.clear();
    } else {
      cur.push_back(block[i]);
    }
  }
  return out;
}

std::string headerValue(const std::vector<Header>& hs, const char* name) {
  for (const auto& h : hs)
    if (h.name == name) return h.value;
  return std::string();
}

// params tipo: text/plain; charset="utf-8"; name="x.txt"
std::string mediaTypeOf(const std::string& ct) {
  std::string t = toLower(trim(ct));
  size_t semi = t.find(';');
  if (semi != std::string::npos) t = t.substr(0, semi);
  return trim(t);
}

std::string paramOf(const std::string& ct, const char* key) {
  std::string lower = toLower(ct);
  std::string k = toLower(key);
  size_t p = 0;
  while (true) {
    p = lower.find(k, p);
    if (p == std::string::npos) return std::string();
    bool okBefore = (p == 0) || lower[p - 1] == ';' || lower[p - 1] == ' ';
    if (!okBefore) { p += k.size(); continue; }
    size_t eq = ct.find('=', p + k.size());
    if (eq == std::string::npos) return std::string();
    size_t i = eq + 1;
    while (i < ct.size() && (ct[i] == ' ' || ct[i] == '\t')) i++;
    std::string val;
    if (i < ct.size() && ct[i] == '"') {
      i++;
      while (i < ct.size() && ct[i] != '"') {
        if (ct[i] == '\\' && i + 1 < ct.size()) i++;
        val.push_back(ct[i]);
        i++;
      }
    } else {
      while (i < ct.size() && ct[i] != ';' && ct[i] != '\r' && ct[i] != '\n') val.push_back(ct[i]), i++;
    }
    return trim(decodeRfc2047(val));
  }
}

std::string decodeBody(const std::string& data, const std::string& cte) {
  std::string enc = toLower(trim(cte));
  if (enc == "base64") {
    std::string out;
    base64Decode(data, out);
    return out;
  }
  if (enc == "quoted-printable") return qpDecode(data);
  return data;
}

struct Part {
  std::vector<Header> headers;
  std::string body;
  std::string partId;
};

void collectParts(const Part& p, const std::string& id, std::vector<std::pair<Part, std::string>>& out,
                  int depth);

std::vector<std::string> splitByBoundary(const std::string& body, const std::string& boundary) {
  std::vector<std::string> parts;
  std::string marker = "--" + boundary;
  size_t pos = body.find(marker);
  if (pos == std::string::npos) return parts;
  pos += marker.size();
  while (true) {
    if (pos + 1 < body.size() && body[pos] == '-' && body[pos + 1] == '-') break;
    size_t lineEnd = body.find("\r\n", pos);
    size_t skip = 2;
    if (lineEnd == std::string::npos) {
      lineEnd = body.find('\n', pos);
      skip = 1;
    }
    if (lineEnd == std::string::npos) break;
    size_t start = lineEnd + skip;
    size_t next = body.find("\r\n" + marker, start);
    size_t nextSkip = 2 + marker.size();
    size_t alt = body.find("\n" + marker, start);
    if (alt != std::string::npos && (next == std::string::npos || alt < next)) {
      next = alt;
      nextSkip = 1 + marker.size();
    }
    if (next == std::string::npos) {
      parts.push_back(body.substr(start));
      break;
    }
    parts.push_back(body.substr(start, next - start));
    pos = next + nextSkip;
  }
  return parts;
}

void splitPart(const std::string& raw, Part& part) {
  size_t hEnd = raw.find("\r\n\r\n");
  size_t sep = 4;
  if (hEnd == std::string::npos) {
    hEnd = raw.find("\n\n");
    sep = 2;
  }
  if (hEnd == std::string::npos) {
    part.headers = parseHeaders(raw);
    part.body.clear();
    return;
  }
  part.headers = parseHeaders(raw.substr(0, hEnd));
  part.body = raw.substr(hEnd + sep);
}

void walkPart(const Part& part, const std::string& id, int depth, ParsedMessage& out,
              std::vector<AttachmentInfo>& atts) {
  std::string ct = headerValue(part.headers, "content-type");
  if (ct.empty()) ct = "text/plain; charset=us-ascii";
  std::string mtype = mediaTypeOf(ct);
  std::string disp = headerValue(part.headers, "content-disposition");
  std::string dispType = mediaTypeOf(disp);
  std::string filename = paramOf(disp, "filename");
  if (filename.empty()) filename = paramOf(ct, "name");
  std::string charset = paramOf(ct, "charset");
  std::string cte = headerValue(part.headers, "content-transfer-encoding");

  if (mtype.rfind("multipart/", 0) == 0 && depth < 8) {
    std::string boundary = paramOf(ct, "boundary");
    if (!boundary.empty()) {
      auto children = splitByBoundary(part.body, boundary);
      int idx = 0;
      for (const auto& child : children) {
        Part cp;
        splitPart(child, cp);
        if (cp.headers.empty() && trim(cp.body).empty()) continue;
        idx++;
        std::string childId = id.empty() ? std::to_string(idx) : id + "." + std::to_string(idx);
        walkPart(cp, childId, depth + 1, out, atts);
      }
      return;
    }
  }

  std::string decoded = decodeBody(part.body, cte);
  bool isText = (mtype == "text/plain" || mtype == "text/html");
  bool isAttachment = (dispType == "attachment") || (!filename.empty() && dispType != "inline") ||
                      (!isText && !mtype.empty() && mtype != "message/rfc822" && dispType != "inline");
  if (mtype == "text/plain" && !isAttachment) {
    std::string text = toUtf8(decoded, charset.empty() ? "utf-8" : charset);
    if (out.bodyText.empty()) out.bodyText = text;
  } else if (mtype == "text/html" && !isAttachment) {
    out.bodyHtml = toUtf8(decoded, charset.empty() ? "utf-8" : charset);
  } else if (isAttachment) {
    AttachmentInfo a;
    a.partId = id.empty() ? "1" : id;
    a.filename = filename.empty() ? ("adjunto-" + a.partId) : filename;
    a.contentType = mtype;
    a.size = (uint32_t)decoded.size();
    atts.push_back(a);
  }
}

}  // namespace

bool parseMessage(const std::string& raw, ParsedMessage& out, std::string& err) {
  out = ParsedMessage();
  if (trim(raw).empty()) { err = "Mensaje vacio."; return false; }
  Part root;
  splitPart(raw, root);
  out.rawHeaders.clear();
  for (const auto& h : root.headers) out.rawHeaders += h.name + ": " + h.value + "\r\n";
  out.subject = decodeRfc2047(headerValue(root.headers, "subject"));
  std::string from = headerValue(root.headers, "from");
  std::string fromDec = decodeRfc2047(from);
  size_t lt = fromDec.find('<');
  if (lt != std::string::npos) {
    size_t gt = fromDec.find('>', lt);
    out.fromAddr = trim(fromDec.substr(lt + 1, gt == std::string::npos ? std::string::npos : gt - lt - 1));
    out.fromName = trim(fromDec.substr(0, lt));
    if (!out.fromName.empty() && out.fromName.back() == '"' && out.fromName.front() == '"')
      out.fromName = out.fromName.substr(1, out.fromName.size() - 2);
    out.fromName = trim(out.fromName);
  } else {
    out.fromAddr = trim(fromDec);
  }
  out.toText = decodeRfc2047(headerValue(root.headers, "to"));
  out.ccText = decodeRfc2047(headerValue(root.headers, "cc"));
  out.dateText = headerValue(root.headers, "date");

  std::vector<AttachmentInfo> atts;
  walkPart(root, "", 0, out, atts);
  out.attachments = atts;
  if (out.bodyText.empty() && !out.bodyHtml.empty()) out.bodyText = htmlToText(out.bodyHtml);
  if (out.bodyText.empty() && out.bodyHtml.empty() && atts.empty()) {
    err = "El mensaje no tiene texto legible.";
    return false;
  }
  if (out.bodyText.empty()) out.bodyText = "(Este mensaje solo trae adjuntos.)";
  return true;
}

std::vector<std::string> parseAddressList(const std::string& s) {
  std::vector<std::string> out;
  std::string cur;
  int depth = 0;
  bool inQuote = false;
  for (char c : s) {
    if (c == '"') inQuote = !inQuote;
    if (!inQuote && c == '<') depth++;
    if (!inQuote && c == '>') depth--;
    if (c == ',' && depth == 0 && !inQuote) {
      if (!trim(cur).empty()) out.push_back(trim(cur));
      cur.clear();
      continue;
    }
    cur.push_back(c);
  }
  if (!trim(cur).empty()) out.push_back(trim(cur));
  return out;
}

static std::string randomBoundary() {
  static unsigned counter = 0;
  char buf[64];
  snprintf(buf, sizeof buf, "----=_CorreoOL_%u_%lu", ++counter, (unsigned long)time(nullptr));
  return buf;
}

std::string buildMimeMessage(const OutgoingMessage& m) {
  std::string msg;
  std::string fromAddr = m.fromAddr;
  std::string fromLine;
  if (!m.fromName.empty()) fromLine = encodeRfc2047(m.fromName) + " <" + fromAddr + ">";
  else fromLine = fromAddr;
  msg += foldHeader("From", fromLine);
  msg += foldHeader("To", m.to);
  if (!m.cc.empty()) msg += foldHeader("Cc", m.cc);
  msg += foldHeader("Subject", encodeRfc2047(m.subject));
  msg += "Date: " + rfc5322DateNow() + "\r\n";
  std::string domain = fromAddr;
  size_t at = domain.find('@');
  if (at != std::string::npos) domain = domain.substr(at + 1);
  char mid[128];
  snprintf(mid, sizeof mid, "<%lu.%u@%s>", (unsigned long)time(nullptr), (unsigned)(rand() % 100000),
           domain.c_str());
  msg += std::string("Message-ID: ") + mid + "\r\n";
  if (!m.inReplyTo.empty()) msg += foldHeader("In-Reply-To", m.inReplyTo);
  if (!m.references.empty()) msg += foldHeader("References", m.references);
  msg += "MIME-Version: 1.0\r\n";

  std::string textPart;
  textPart += "Content-Type: text/plain; charset=UTF-8\r\n";
  textPart += "Content-Transfer-Encoding: base64\r\n\r\n";
  textPart += base64EncodeWrapped(m.bodyText, 76);

  if (m.attachments.empty()) {
    msg += textPart;
  } else {
    std::string boundary = randomBoundary();
    msg += "Content-Type: multipart/mixed; boundary=\"" + boundary + "\"\r\n\r\n";
    msg += "This is a multi-part message in MIME format.\r\n";
    msg += "--" + boundary + "\r\n" + textPart + "\r\n";
    for (const auto& a : m.attachments) {
      std::string ct = a.contentType.empty() ? "application/octet-stream" : a.contentType;
      msg += "--" + boundary + "\r\n";
      msg += "Content-Type: " + ct + "; name=\"" + encodeRfc2047(a.filename) + "\"\r\n";
      msg += "Content-Disposition: attachment; filename=\"" + encodeRfc2047(a.filename) + "\"\r\n";
      msg += "Content-Transfer-Encoding: base64\r\n\r\n";
      msg += base64EncodeWrapped(a.data, 76);
      msg += "\r\n";
    }
    msg += "--" + boundary + "--\r\n";
  }
  return msg;
}

}  // namespace correo
