#include "imap.h"
#include "oauth.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

#include "message.h"
#include "util.h"

namespace correo {
namespace {

struct Value {
  enum Kind { Nil, Atom, Str, List } kind = Nil;
  std::string text;
  std::vector<Value> list;

  bool isAtom(const char* a) const { return kind == Atom && iequals(text, a); }
  const Value* key(const char* k) const {
    if (kind != List) return nullptr;
    for (size_t i = 0; i + 1 < list.size(); i += 2)
      if (list[i].kind == Atom && iequals(list[i].text, k)) return &list[i + 1];
    return nullptr;
  }
};

class Reader {
 public:
  explicit Reader(Stream* s) : s_(s) {}

  int peekChar() {
    if (pos_ >= buf_.size() && !fill()) return -1;
    return (unsigned char)buf_[pos_];
  }
  int getChar() {
    int c = peekChar();
    if (c >= 0) pos_++;
    return c;
  }
  bool readLine(std::string& out) {
    out.clear();
    while (true) {
      int c = getChar();
      if (c < 0) return !out.empty();
      if (c == '\n') {
        if (!out.empty() && out.back() == '\r') out.pop_back();
        return true;
      }
      out.push_back((char)c);
    }
  }
  bool readBytes(size_t n, std::string& out) {
    out.clear();
    out.reserve(n);
    while (out.size() < n) {
      if (pos_ >= buf_.size() && !fill()) return false;
      size_t take = std::min(n - out.size(), buf_.size() - pos_);
      out.append(buf_, pos_, take);
      pos_ += take;
    }
    return true;
  }

 private:
  bool fill() {
    if (!s_) return false;
    char tmp[8192];
    int n = s_->read(tmp, sizeof tmp);
    if (n <= 0) return false;
    buf_.erase(0, pos_);
    pos_ = 0;
    buf_.append(tmp, (size_t)n);
    return true;
  }

  Stream* s_;
  std::string buf_;
  size_t pos_ = 0;
};

void skipSpace(Reader& r) {
  while (true) {
    int c = r.peekChar();
    if (c == ' ' || c == '\t') r.getChar();
    else break;
  }
}

bool parseValue(Reader& r, Value& v, std::string& err);

bool parseList(Reader& r, Value& v, std::string& err) {
  v.kind = Value::List;
  r.getChar();  // '('
  while (true) {
    skipSpace(r);
    int c = r.peekChar();
    if (c < 0) { err = "Respuesta incompleta del servidor."; return false; }
    if (c == ')') { r.getChar(); return true; }
    Value item;
    if (!parseValue(r, item, err)) return false;
    v.list.push_back(item);
  }
}

bool parseQuoted(Reader& r, std::string& out) {
  r.getChar();  // '"'
  while (true) {
    int c = r.getChar();
    if (c < 0) return false;
    if (c == '"') return true;
    if (c == '\\') {
      int n = r.getChar();
      if (n < 0) return false;
      out.push_back((char)n);
      continue;
    }
    out.push_back((char)c);
  }
}

bool parseLiteral(Reader& r, std::string& out) {
  r.getChar();  // '{'
  std::string num;
  int c;
  while ((c = r.getChar()) >= 0 && c != '}') {
    if (c >= '0' && c <= '9') num.push_back((char)c);
  }
  if (c < 0) return false;
  r.getChar();  // '\r'
  r.getChar();  // '\n'
  return r.readBytes((size_t)atoi(num.c_str()), out);
}

bool parseValue(Reader& r, Value& v, std::string& err) {
  skipSpace(r);
  int c = r.peekChar();
  if (c < 0) { err = "Respuesta incompleta del servidor."; return false; }
  if (c == '(') return parseList(r, v, err);
  if (c == '"') { v.kind = Value::Str; return parseQuoted(r, v.text); }
  if (c == '{') { v.kind = Value::Str; return parseLiteral(r, v.text); }
  std::string atom;
  while (true) {
    int x = r.peekChar();
    if (x < 0 || x == ' ' || x == '\t' || x == '\r' || x == '\n' || x == '(' || x == ')' || x == '"')
      break;
    atom.push_back((char)r.getChar());
  }
  if (atom.empty()) { err = "Respuesta inesperada del servidor."; return false; }
  if (iequals(atom, "NIL")) v.kind = Value::Nil;
  else { v.kind = Value::Atom; v.text = atom; }
  return true;
}

struct Response {
  char kind = 0;  // '*', '+', 0 = etiquetada
  std::string tag;
  std::string status;
  std::string text;
  long number = -1;
  std::string keyword;
  Value data;
};

bool parseRestOfLine(Reader& r, Value& data, std::string& err) {
  data.kind = Value::List;
  while (true) {
    skipSpace(r);
    int c = r.peekChar();
    if (c < 0) return true;
    if (c == '\r') { r.getChar(); if (r.peekChar() == '\n') r.getChar(); return true; }
    if (c == '\n') { r.getChar(); return true; }
    Value item;
    if (!parseValue(r, item, err)) return false;
    data.list.push_back(item);
  }
}

std::string readAtomToken(Reader& r) {
  std::string a;
  while (true) {
    int x = r.peekChar();
    if (x < 0 || x == ' ' || x == '\t' || x == '\r' || x == '\n') break;
    a.push_back((char)r.getChar());
  }
  return a;
}

bool readResponse(Reader& r, Response& resp, std::string& err) {
  while (true) {
    skipSpace(r);
    int c = r.peekChar();
    if (c < 0) { err = "Se corto la conexion con el servidor."; return false; }
    if (c == '\r' || c == '\n') { r.getChar(); continue; }
    break;
  }
  std::string tok = readAtomToken(r);
  if (tok.empty()) { err = "Respuesta vacia del servidor."; return false; }
  if (tok[0] == '+') {
    resp.kind = '+';
    r.readLine(resp.text);
    return true;
  }
  if (tok == "*") {
    resp.kind = '*';
    skipSpace(r);
    int c = r.peekChar();
    if (c >= '0' && c <= '9') {
      std::string num = readAtomToken(r);
      resp.number = atol(num.c_str());
      skipSpace(r);
      resp.keyword = readAtomToken(r);
      skipSpace(r);
      int d = r.peekChar();
      if (d == '(') {
        if (!parseValue(r, resp.data, err)) return false;
      } else {
        if (!parseRestOfLine(r, resp.data, err)) return false;
      }
    } else {
      resp.keyword = readAtomToken(r);
      if (!parseRestOfLine(r, resp.data, err)) return false;
      std::string txt;
      for (const auto& v : resp.data.list) {
        if (v.kind == Value::Atom || v.kind == Value::Str) {
          if (!txt.empty()) txt += " ";
          txt += v.text;
        }
      }
      resp.text = txt;
    }
    return true;
  }
  resp.kind = 0;
  resp.tag = tok;
  skipSpace(r);
  resp.status = readAtomToken(r);
  r.readLine(resp.text);
  return true;
}

std::time_t parseInternalDate(const std::string& s) {
  // "09-Dec-2026 19:05:06 -0500"
  int day = 0, year = 0, hh = 0, mm = 0, ss = 0;
  char mon[16] = {0};
  int off = 0;
  if (sscanf(s.c_str(), "%d-%15[A-Za-z]-%d %d:%d:%d %d", &day, mon, &year, &hh, &mm, &ss, &off) < 6)
    return 0;
  static const char* names[] = {"jan", "feb", "mar", "apr", "may", "jun",
                                "jul", "aug", "sep", "oct", "nov", "dec"};
  int m = 0;
  for (int i = 0; i < 12; i++)
    if (iequals(std::string(mon).substr(0, 3), names[i])) m = i + 1;
  if (!m) return 0;
  struct tm tmv;
  memset(&tmv, 0, sizeof tmv);
  tmv.tm_year = year - 1900;
  tmv.tm_mon = m - 1;
  tmv.tm_mday = day;
  tmv.tm_hour = hh;
  tmv.tm_min = mm;
  tmv.tm_sec = ss;
#ifdef _WIN32
  time_t t = _mkgmtime(&tmv);
#else
  time_t t = timegm(&tmv);
#endif
  if (t == (time_t)-1) return 0;
  int sign = 1;
  if (off < 0) { sign = -1; off = -off; }
  return t - sign * ((off / 100) * 60 + (off % 100)) * 60;
}

bool isTextValue(const Value& v) { return v.kind == Value::Atom || v.kind == Value::Str; }

void dumpValue(const Value& v, int depth, std::string& out) {
  std::string pad((size_t)depth * 2, ' ');
  switch (v.kind) {
    case Value::Nil: out += pad + "NIL\n"; break;
    case Value::Atom: out += pad + "A:" + v.text.substr(0, 40) + "\n"; break;
    case Value::Str: out += pad + "S:" + v.text.substr(0, 40) + "\n"; break;
    case Value::List:
      out += pad + "LIST(" + std::to_string(v.list.size()) + ")\n";
      for (const auto& c : v.list) dumpValue(c, depth + 1, out);
      break;
  }
}

void walkBodyStructure(const Value& v, const std::string& prefix, std::vector<AttachmentInfo>& out,
                       bool& hasAttachments) {
  if (v.kind != Value::List || v.list.empty()) return;
  if (v.list[0].kind == Value::List) {
    // multipart: lista de partes y luego el subtipo
    for (size_t i = 0; i < v.list.size(); i++) {
      if (v.list[i].kind != Value::List) break;
      std::string partNo =
          prefix.empty() ? std::to_string(i + 1) : prefix + "." + std::to_string(i + 1);
      walkBodyStructure(v.list[i], partNo, out, hasAttachments);
    }
    return;
  }
  std::string type = (v.list.size() > 0 && isTextValue(v.list[0])) ? toLower(v.list[0].text) : "";
  std::string subtype = (v.list.size() > 1 && isTextValue(v.list[1])) ? toLower(v.list[1].text) : "";
  std::string name;
  if (v.list.size() > 2 && v.list[2].kind == Value::List) {
    for (size_t i = 0; i + 1 < v.list[2].list.size(); i += 2) {
      if (isTextValue(v.list[2].list[i]) && iequals(v.list[2].list[i].text, "name") &&
          isTextValue(v.list[2].list[i + 1]))
        name = decodeRfc2047(toUtf8(v.list[2].list[i + 1].text, "utf-8"));
    }
  }
  uint32_t size = 0;
  if (v.list.size() > 6 && isTextValue(v.list[6])) size = (uint32_t)atol(v.list[6].text.c_str());
  std::string disp, filename;
  for (size_t i = 7; i < v.list.size(); i++) {
    if (v.list[i].kind != Value::List || v.list[i].list.empty()) continue;
    if (!isTextValue(v.list[i].list[0])) continue;
    if (!iequals(v.list[i].list[0].text, "attachment") && !iequals(v.list[i].list[0].text, "inline"))
      continue;
    disp = toLower(v.list[i].list[0].text);
    if (v.list[i].list.size() > 1 && v.list[i].list[1].kind == Value::List) {
      for (size_t k = 0; k + 1 < v.list[i].list[1].list.size(); k += 2) {
        if (isTextValue(v.list[i].list[1].list[k]) &&
            iequals(v.list[i].list[1].list[k].text, "filename") &&
            isTextValue(v.list[i].list[1].list[k + 1]))
          filename = decodeRfc2047(toUtf8(v.list[i].list[1].list[k + 1].text, "utf-8"));
      }
    }
  }
  if (filename.empty()) filename = name;
  bool isBodyText =
      (type == "text" && (subtype == "plain" || subtype == "html") && disp != "attachment");
  bool isAttachment = (disp == "attachment") || (!filename.empty() && !isBodyText);
  if (isAttachment) {
    AttachmentInfo a;
    a.partId = prefix.empty() ? "1" : prefix;
    a.filename = filename.empty() ? ("adjunto-" + a.partId) : filename;
    a.contentType = type + "/" + subtype;
    a.size = size;
    out.push_back(a);
    hasAttachments = true;
  }
}

void fillSummaryFromFetch(const Value& data, MessageSummary& m) {
  const Value* uid = data.key("UID");
  if (uid && uid->kind == Value::Atom) m.uid = (uint32_t)atol(uid->text.c_str());
  const Value* size = data.key("RFC822.SIZE");
  if (size && size->kind == Value::Atom) m.size = (uint32_t)atol(size->text.c_str());
  const Value* flags = data.key("FLAGS");
  if (flags && flags->kind == Value::List) {
    for (const auto& f : flags->list) {
      if (f.kind != Value::Atom) continue;
      if (iequals(f.text, "\\Seen")) m.seen = true;
      else if (iequals(f.text, "\\Flagged")) m.flagged = true;
      else if (iequals(f.text, "\\Answered")) m.answered = true;
      else if (iequals(f.text, "\\Draft")) m.draft = true;
      else if (iequals(f.text, "\\Deleted")) m.deleted = true;
    }
  }
  const Value* idate = data.key("INTERNALDATE");
  if (idate && idate->kind == Value::Str) m.date = parseInternalDate(idate->text);
  const Value* env = data.key("ENVELOPE");
  if (env && env->kind == Value::List && env->list.size() >= 5) {
    const Value& subj = env->list[1];
    if (subj.kind == Value::Str) m.subject = decodeRfc2047(toUtf8(subj.text, "utf-8"));
    const Value& from = env->list[2];
    if (from.kind == Value::List && !from.list.empty() && from.list[0].kind == Value::List) {
      const Value& a = from.list[0];
      if (a.list.size() >= 4) {
        if (a.list[0].kind == Value::Str) m.fromName = decodeRfc2047(toUtf8(a.list[0].text, "utf-8"));
        std::string mailbox = a.list[2].kind == Value::Str ? a.list[2].text : (a.list[2].kind == Value::Atom ? a.list[2].text : "");
        std::string host = a.list[3].kind == Value::Str ? a.list[3].text : (a.list[3].kind == Value::Atom ? a.list[3].text : "");
        m.fromAddr = mailbox + (host.empty() ? "" : "@" + host);
      }
    }
    const Value& datev = env->list[0];
    if (datev.kind == Value::Str) {
      m.dateRaw = datev.text;
      if (!m.date) m.date = parseRfc5322Date(datev.text);
    }
    const Value& to = env->list[5];
    if (to.kind == Value::List) {
      std::vector<std::string> parts;
      for (const auto& a : to.list) {
        if (a.kind != Value::List || a.list.size() < 4) continue;
        std::string mailbox = a.list[2].kind == Value::Str ? a.list[2].text : (a.list[2].kind == Value::Atom ? a.list[2].text : "");
        std::string host = a.list[3].kind == Value::Str ? a.list[3].text : (a.list[3].kind == Value::Atom ? a.list[3].text : "");
        if (!mailbox.empty()) parts.push_back(mailbox + (host.empty() ? "" : "@" + host));
      }
      m.toText = join(parts, ", ");
    }
  }
  if (m.subject.empty()) m.subject = "(sin asunto)";
}

}  // namespace

// ---------------------------------------------------------------------------

struct ImapClient::Impl {
  std::string host, user, password;
  int port = 993;
  bool implicitTls = true;
  int timeoutMs = 45000;
  Socket sock;
  std::unique_ptr<Stream> stream;
  std::unique_ptr<Reader> reader;
  int tagSeq = 0;
  std::vector<std::string> capabilities;
  bool connected = false;
  bool loggedIn = false;
  std::string selected;
  std::string lastErr;

  std::string nextTag() {
    char buf[16];
    snprintf(buf, sizeof buf, "A%04d", ++tagSeq);
    return buf;
  }
  bool hasCap(const char* c) const {
    for (const auto& x : capabilities)
      if (iequals(x, c)) return true;
    return false;
  }
  bool writeRaw(const std::string& data, std::string& err) {
    if (!stream || !stream->write(data.data(), data.size())) {
      err = stream ? stream->error() : "Sin conexion.";
      if (err.empty()) err = "No se pudo enviar al servidor.";
      return false;
    }
    return true;
  }
  bool runCommand(const std::string& cmd, std::vector<Response>& untagged, Response& tagged,
                  std::string& err) {
    std::string tag = nextTag();
    if (!writeRaw(tag + " " + cmd + "\r\n", err)) return false;
    while (true) {
      Response r;
      if (!readResponse(*reader, r, err)) return false;
      if (r.kind == 0) {
        if (r.tag == tag) { tagged = r; break; }
        continue;
      }
      if (r.kind == '*' && iequals(r.keyword, "BYE")) {
        err = "El servidor cerro la sesion: " + r.text;
        return false;
      }
      untagged.push_back(r);
    }
    if (!iequals(tagged.status, "OK")) {
      err = tagged.status + " " + tagged.text;
      return false;
    }
    return true;
  }
  bool runLiteralCommand(const std::string& prefix, const std::string& literal,
                         std::vector<Response>& untagged, Response& tagged, std::string& err) {
    std::string tag = nextTag();
    char size[32];
    snprintf(size, sizeof size, "{%zu}", literal.size());
    if (!writeRaw(tag + " " + prefix + " " + size + "\r\n", err)) return false;
    // espera continuacion
    while (true) {
      Response r;
      if (!readResponse(*reader, r, err)) return false;
      if (r.kind == '+') break;
      if (r.kind == 0) {
        if (r.tag == tag) {
          err = r.status + " " + r.text;
          return false;
        }
        continue;
      }
      untagged.push_back(r);
    }
    if (!writeRaw(literal, err)) return false;
    if (!writeRaw("\r\n", err)) return false;
    while (true) {
      Response r;
      if (!readResponse(*reader, r, err)) return false;
      if (r.kind == 0 && r.tag == tag) { tagged = r; break; }
      untagged.push_back(r);
    }
    if (!iequals(tagged.status, "OK")) {
      err = tagged.status + " " + tagged.text;
      return false;
    }
    return true;
  }
  bool refreshCapabilities(std::string& err) {
    std::vector<Response> un;
    Response tagged;
    capabilities.clear();
    if (!runCommand("CAPABILITY", un, tagged, err)) return false;
    for (const auto& r : un) {
      if (!iequals(r.keyword, "CAPABILITY")) continue;
      for (const auto& v : r.data.list)
        if (v.kind == Value::Atom) capabilities.push_back(v.text);
    }
    return true;
  }
};

ImapClient::ImapClient(const std::string& host, int port, bool implicitTls,
                       const std::string& user, const std::string& password, int timeoutMs)
    : d_(new Impl()) {
  d_->host = host;
  d_->port = port;
  d_->implicitTls = implicitTls;
  d_->user = user;
  d_->password = password;
  d_->timeoutMs = timeoutMs;
}

ImapClient::~ImapClient() {
  if (d_->connected) logout();
}

bool ImapClient::isConnected() const { return d_->connected; }

bool ImapClient::connect(std::string& err) {
  std::string e;
  if (!Socket::globalInit(e)) { err = e; return false; }
  if (!d_->sock.connectTo(d_->host, d_->port, d_->timeoutMs, err)) return false;
  if (d_->implicitTls) {
    if (!tlsAvailable()) {
      err = "Esta version no tiene cifrado TLS disponible.";
      return false;
    }
    d_->stream = makeTlsStream(std::move(d_->sock), d_->host, d_->timeoutMs, err);
    if (!d_->stream) return false;
  } else {
    d_->stream = makePlainStream(std::move(d_->sock));
  }
  d_->reader.reset(new Reader(d_->stream.get()));
  d_->connected = true;
  // saludo
  Response greet;
  if (!readResponse(*d_->reader, greet, err)) return false;
  if (greet.kind == '*' && iequals(greet.keyword, "BYE")) {
    err = "El servidor rechazo la conexion: " + greet.text;
    return false;
  }
  if (greet.kind == '*' && iequals(greet.keyword, "OK")) {
    // capacidades anunciadas en el saludo
    for (const auto& v : greet.data.list) {
      if (v.kind == Value::Atom && v.text.size() > 1 && v.text[0] == '[') continue;
    }
  }
  if (!d_->refreshCapabilities(err)) return false;
  // STARTTLS si hace falta
  if (!d_->implicitTls && d_->hasCap("STARTTLS")) {
    std::vector<Response> un;
    Response tagged;
    if (!d_->runCommand("STARTTLS", un, tagged, err)) return false;
    d_->stream = makeTlsStream(std::move(d_->sock), d_->host, d_->timeoutMs, err);
    if (!d_->stream) return false;
    d_->reader.reset(new Reader(d_->stream.get()));
    if (!d_->refreshCapabilities(err)) return false;
  }
  return true;
}

bool ImapClient::login(std::string& err) {
  if (!d_->connected) { err = "Sin conexion con el servidor."; return false; }
  // Con la cuenta de Google el permiso viaja como "oauth2:<permiso>" y se usa
  // XOAUTH2, que es lo que acepta Gmail para IMAP.
  const std::string kOauthPrefix = "oauth2:";
  if (d_->password.compare(0, kOauthPrefix.size(), kOauthPrefix) == 0) {
    std::string token = d_->password.substr(kOauthPrefix.size());
    std::string e;
    std::string tag = d_->nextTag();
    if (!d_->writeRaw(tag + " AUTHENTICATE XOAUTH2 " + oauthXoauth2(d_->user, token) + "\r\n", e)) {
      err = e;
      return false;
    }
    while (true) {
      Response rr;
      if (!readResponse(*d_->reader, rr, err)) return false;
      if (rr.kind == '+') {
        // El servidor pide el detalle del error: se responde vacio para cerrar.
        if (!d_->writeRaw("\r\n", e)) { err = e; return false; }
        continue;
      }
      if (rr.kind == 0 && rr.tag == tag) {
        if (!iequals(rr.status, "OK")) {
          err = "Google no acepto el permiso de la cuenta. Hay que volver a entrar con Google.";
          return false;
        }
        d_->loggedIn = true;
        return true;
      }
    }
  }
  std::vector<Response> un;
  Response tagged;
  bool logindisabled = d_->hasCap("LOGINDISABLED");
  if (!logindisabled) {
    std::string cmd = "LOGIN " + quoteString(d_->user) + " " + quoteString(d_->password);
    if (d_->runCommand(cmd, un, tagged, err)) {
      d_->loggedIn = true;
      return true;
    }
    un.clear();
  }
  if (d_->hasCap("AUTH=PLAIN")) {
    std::string tag = d_->nextTag();
    std::string e;
    if (!d_->writeRaw(tag + " AUTHENTICATE PLAIN\r\n", e)) { err = e; return false; }
    Response r;
    if (!readResponse(*d_->reader, r, err)) return false;
    if (r.kind != '+') { err = "El servidor no pidio la contrasena."; return false; }
    std::string payload;
    payload.push_back('\0');
    payload += d_->user;
    payload.push_back('\0');
    payload += d_->password;
    if (!d_->writeRaw(base64Encode(payload) + "\r\n", e)) { err = e; return false; }
    while (true) {
      Response rr;
      if (!readResponse(*d_->reader, rr, err)) return false;
      if (rr.kind == 0 && rr.tag == tag) {
        if (!iequals(rr.status, "OK")) { err = rr.status + " " + rr.text; return false; }
        d_->loggedIn = true;
        return true;
      }
    }
  }
  if (err.empty()) err = "El servidor rechazo el usuario o la contrasena.";
  return false;
}

bool ImapClient::list(std::vector<MailboxInfo>& out, std::string& err) {
  std::vector<Response> un;
  Response tagged;
  if (!d_->runCommand("LIST \"\" \"*\"", un, tagged, err)) return false;
  out.clear();
  for (const auto& r : un) {
    if (!iequals(r.keyword, "LIST")) continue;
    if (r.data.list.size() < 3) continue;
    MailboxInfo mb;
    const Value& flagList = r.data.list[0];
    if (flagList.kind == Value::List) {
      for (const auto& f : flagList.list)
        if (isTextValue(f)) mb.flags.push_back(f.text);
    }
    const Value& delim = r.data.list[1];
    if (delim.kind == Value::Str && !delim.text.empty()) mb.delimiter = delim.text[0];
    const Value& name = r.data.list[2];
    std::string raw = (name.kind == Value::Str) ? name.text : (name.kind == Value::Atom ? name.text : "");
    if (raw.empty()) continue;
    mb.name = decodeMailboxName(raw);
    out.push_back(mb);
  }
  return true;
}

bool ImapClient::select(const std::string& mailbox, bool readOnly, MailboxInfo& out,
                        std::string& err) {
  std::vector<Response> un;
  Response tagged;
  std::string cmd = std::string(readOnly ? "EXAMINE " : "SELECT ") + quoteString(encodeMailboxName(mailbox));
  if (!d_->runCommand(cmd, un, tagged, err)) return false;
  out = MailboxInfo();
  out.name = mailbox;
  for (const auto& r : un) {
    if (iequals(r.keyword, "EXISTS") && r.number >= 0) out.messages = (uint32_t)r.number;
    if (iequals(r.keyword, "OK")) {
      std::string t = r.text;
      size_t p = t.find("[UNSEEN ");
      if (p != std::string::npos) out.unseen = (uint32_t)atol(t.c_str() + p + 8);
      p = t.find("[UIDNEXT ");
      if (p != std::string::npos) out.uidNext = (uint32_t)atol(t.c_str() + p + 9);
      p = t.find("[UIDVALIDITY ");
      if (p != std::string::npos) out.uidValidity = (uint32_t)atol(t.c_str() + p + 13);
    }
  }
  d_->selected = mailbox;
  return true;
}

namespace {
const char* kSummaryFields = "(UID FLAGS RFC822.SIZE INTERNALDATE ENVELOPE BODYSTRUCTURE)";
}

bool ImapClient::fetchSummaries(uint32_t seqFrom, uint32_t seqTo,
                               std::vector<MessageSummary>& out, std::string& err) {
  out.clear();
  if (seqTo < seqFrom) return true;
  const uint32_t kChunk = 40;
  for (uint32_t start = seqFrom; start <= seqTo; start += kChunk) {
    uint32_t end = std::min(seqTo, start + kChunk - 1);
    char range[64];
    snprintf(range, sizeof range, "%u:%u", start, end);
    std::vector<Response> un;
    Response tagged;
    if (!d_->runCommand(std::string("FETCH ") + range + " " + kSummaryFields, un, tagged, err))
      return false;
    for (const auto& r : un) {
      if (!iequals(r.keyword, "FETCH")) continue;
      MessageSummary m;
      m.seq = (uint32_t)r.number;
      fillSummaryFromFetch(r.data, m);
      const Value* bs = r.data.key("BODYSTRUCTURE");
      if (bs) {
        std::vector<AttachmentInfo> atts;
        bool has = false;
        walkBodyStructure(*bs, "", atts, has);
        m.hasAttachments = has;
      }
      if (getenv("CORREO_DEBUG")) {
        fprintf(stderr, "[dbg] seq=%u uid=%u att=%d pairs=%zu bskind=%d\n", m.seq, m.uid,
                (int)m.hasAttachments, r.data.list.size(), bs ? (int)bs->kind : -1);
        if (bs && getenv("CORREO_DEBUG_TREE")) {
          std::string tree;
          dumpValue(*bs, 0, tree);
          fprintf(stderr, "%s", tree.c_str());
        }
      }
      out.push_back(m);
    }
  }
  return true;
}

bool ImapClient::fetchSummariesByUid(const std::vector<uint32_t>& uids,
                                    std::vector<MessageSummary>& out, std::string& err) {
  out.clear();
  const size_t kChunk = 40;
  for (size_t i = 0; i < uids.size(); i += kChunk) {
    std::vector<std::string> nums;
    for (size_t k = i; k < std::min(uids.size(), i + kChunk); k++) nums.push_back(std::to_string(uids[k]));
    std::vector<Response> un;
    Response tagged;
    if (!d_->runCommand("UID FETCH " + join(nums, ",") + " " + kSummaryFields, un, tagged, err))
      return false;
    for (const auto& r : un) {
      if (!iequals(r.keyword, "FETCH")) continue;
      MessageSummary m;
      m.seq = (uint32_t)r.number;
      fillSummaryFromFetch(r.data, m);
      const Value* bs = r.data.key("BODYSTRUCTURE");
      if (bs) {
        std::vector<AttachmentInfo> atts;
        bool has = false;
        walkBodyStructure(*bs, "", atts, has);
        m.hasAttachments = has;
      }
      out.push_back(m);
    }
  }
  return true;
}

bool ImapClient::fetchMessage(uint32_t uid, FullMessage& out, std::string& err) {
  std::vector<Response> un;
  Response tagged;
  char cmd[128];
  snprintf(cmd, sizeof cmd, "UID FETCH %u (UID FLAGS RFC822.SIZE INTERNALDATE ENVELOPE BODYSTRUCTURE BODY.PEEK[])",
           uid);
  if (!d_->runCommand(cmd, un, tagged, err)) return false;
  out = FullMessage();
  for (const auto& r : un) {
    if (!iequals(r.keyword, "FETCH")) continue;
    fillSummaryFromFetch(r.data, out.info);
    const Value* body = r.data.key("BODY[]");
    if (!body) body = r.data.key("BODY.PEEK[]");
    if (!body) body = r.data.key("RFC822");
    if (body && body->kind == Value::Str) out.raw = body->text;
  }
  if (out.raw.empty()) {
    err = "El servidor no envio el contenido del mensaje.";
    return false;
  }
  ParsedMessage parsed;
  if (!parseMessage(out.raw, parsed, err)) return false;
  out.bodyText = parsed.bodyText;
  out.bodyHtml = parsed.bodyHtml;
  out.attachments = parsed.attachments;
  if (out.info.subject.empty() && !parsed.subject.empty()) out.info.subject = parsed.subject;
  if (out.info.fromAddr.empty() && !parsed.fromAddr.empty()) {
    out.info.fromAddr = parsed.fromAddr;
    out.info.fromName = parsed.fromName;
  }
  return true;
}

bool ImapClient::fetchPart(uint32_t uid, const std::string& partId, std::string& bytes,
                           std::string& err) {
  std::vector<Response> un;
  Response tagged;
  char cmd[160];
  snprintf(cmd, sizeof cmd, "UID FETCH %u (BODY.PEEK[%s])", uid, partId.c_str());
  if (!d_->runCommand(cmd, un, tagged, err)) return false;
  for (const auto& r : un) {
    if (!iequals(r.keyword, "FETCH")) continue;
    for (size_t i = 0; i + 1 < r.data.list.size(); i += 2) {
      if (r.data.list[i].kind == Value::Atom && iStartsWith(r.data.list[i].text, "BODY[") &&
          r.data.list[i + 1].kind == Value::Str) {
        bytes = r.data.list[i + 1].text;
        return true;
      }
    }
  }
  err = "El servidor no envio el adjunto.";
  return false;
}

bool ImapClient::search(const SearchQuery& q, std::vector<uint32_t>& uids, std::string& err) {
  std::vector<std::string> parts;
  parts.push_back("UID SEARCH");
  bool nonAscii = false;
  for (const std::string* s : {&q.text, &q.from, &q.subject, &q.to})
    if (!isAscii(*s)) nonAscii = true;
  std::string charsetPrefix = nonAscii ? "CHARSET UTF-8 " : "";
  if (!q.from.empty()) parts.push_back("FROM " + quoteString(q.from));
  if (!q.subject.empty()) parts.push_back("SUBJECT " + quoteString(q.subject));
  if (!q.to.empty()) parts.push_back("TO " + quoteString(q.to));
  if (!q.text.empty()) parts.push_back("TEXT " + quoteString(q.text));
  if (!q.since.empty()) parts.push_back("SINCE " + q.since);
  if (!q.before.empty()) parts.push_back("BEFORE " + q.before);
  if (q.unseenOnly) parts.push_back("UNSEEN");
  if (parts.size() == 1) parts.push_back("ALL");
  std::string cmd = parts[0] + " " + charsetPrefix;
  for (size_t i = 1; i < parts.size(); i++) {
    if (i > 1) cmd += " ";
    cmd += parts[i];
  }
  std::vector<Response> un;
  Response tagged;
  if (!d_->runCommand(cmd, un, tagged, err)) {
    if (nonAscii) {
      // reintenta sin CHARSET
      std::string cmd2 = "UID SEARCH ";
      for (size_t i = 1; i < parts.size(); i++) {
        if (i > 1) cmd2 += " ";
        cmd2 += parts[i];
      }
      un.clear();
      if (!d_->runCommand(cmd2, un, tagged, err)) return false;
    } else {
      return false;
    }
  }
  uids.clear();
  for (const auto& r : un) {
    if (!iequals(r.keyword, "SEARCH")) continue;
    for (const auto& v : r.data.list)
      if (v.kind == Value::Atom) uids.push_back((uint32_t)atol(v.text.c_str()));
  }
  return true;
}

bool ImapClient::append(const std::string& mailbox, const std::vector<std::string>& flags,
                        const std::string& message, std::string& err) {
  std::string flagList;
  if (!flags.empty()) flagList = "(" + join(flags, " ") + ") ";
  std::string prefix = "APPEND " + quoteString(encodeMailboxName(mailbox)) + " " + flagList;
  std::vector<Response> un;
  Response tagged;
  return d_->runLiteralCommand(trimRight(prefix), message, un, tagged, err);
}

bool ImapClient::setFlag(uint32_t uid, const std::string& flag, bool add, std::string& err) {
  std::vector<Response> un;
  Response tagged;
  char cmd[160];
  snprintf(cmd, sizeof cmd, "UID STORE %u %sFLAGS.SILENT (%s)", uid, add ? "+" : "-", flag.c_str());
  return d_->runCommand(cmd, un, tagged, err);
}

bool ImapClient::copyTo(uint32_t uid, const std::string& mailbox, std::string& err) {
  std::vector<Response> un;
  Response tagged;
  std::string cmd = "UID COPY " + std::to_string(uid) + " " + quoteString(encodeMailboxName(mailbox));
  return d_->runCommand(cmd, un, tagged, err);
}

bool ImapClient::deleteMessages(const std::vector<uint32_t>& uids, const std::string& trashMailbox,
                                std::string& err) {
  if (uids.empty()) return true;
  for (uint32_t uid : uids) {
    if (!trashMailbox.empty()) copyTo(uid, trashMailbox, err);
    if (!setFlag(uid, "\\Deleted", true, err)) return false;
  }
  std::vector<Response> un;
  Response tagged;
  if (d_->hasCap("UIDPLUS")) {
    std::vector<std::string> nums;
    for (uint32_t u : uids) nums.push_back(std::to_string(u));
    return d_->runCommand("UID EXPUNGE " + join(nums, ","), un, tagged, err);
  }
  return d_->runCommand("EXPUNGE", un, tagged, err);
}

bool ImapClient::logout() {
  if (!d_->connected) return true;
  std::string err;
  std::vector<Response> un;
  Response tagged;
  d_->runCommand("LOGOUT", un, tagged, err);
  d_->connected = false;
  if (d_->stream) d_->stream->close();
  return true;
}

FolderSet resolveFolders(const std::vector<MailboxInfo>& boxes) {
  FolderSet fs;
  fs.valid = !boxes.empty();
  auto hasFlag = [](const MailboxInfo& b, const char* flag) {
    for (const auto& f : b.flags)
      if (iequals(f, flag)) return true;
    return false;
  };
  auto matches = [](const std::string& name, const std::vector<const char*>& names) {
    std::string base = name;
    size_t slash = base.find_last_of("/.");
    if (slash != std::string::npos) base = base.substr(slash + 1);
    for (const char* n : names)
      if (iequals(base, n) || iequals(name, n)) return true;
    return false;
  };
  for (const auto& b : boxes) {
    if (fs.sent.empty() && hasFlag(b, "\\Sent")) fs.sent = b.name;
    if (fs.drafts.empty() && hasFlag(b, "\\Drafts")) fs.drafts = b.name;
    if (fs.trash.empty() && hasFlag(b, "\\Trash")) fs.trash = b.name;
  }
  for (const auto& b : boxes) {
    if (fs.sent.empty() && matches(b.name, {"sent", "enviados", "sent items", "sent messages",
                                            "elementos enviados", "enviado"}))
      fs.sent = b.name;
    if (fs.drafts.empty() && matches(b.name, {"drafts", "borradores", "borrador", "draft"}))
      fs.drafts = b.name;
    if (fs.trash.empty() &&
        matches(b.name, {"trash", "papelera", "deleted items", "eliminados", "basura", "deleted"}))
      fs.trash = b.name;
    if (iequals(b.name, "INBOX")) fs.inbox = b.name;
  }
  return fs;
}

std::string ImapClient::quoteString(const std::string& s) {
  std::string out = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') out.push_back('\\');
    if (c == '\r' || c == '\n') continue;
    out.push_back(c);
  }
  out.push_back('"');
  return out;
}

std::string ImapClient::encodeMailboxName(const std::string& utf8) {
  // UTF-7 modificado (RFC 3501 5.1.3)
  std::string out;
  std::wstring w = utf8ToWide(utf8);
  size_t i = 0;
  while (i < w.size()) {
    wchar_t c = w[i];
    if (c == L'&') { out += "&-"; i++; continue; }
    if (c >= 0x20 && c < 0x7F) { out.push_back((char)c); i++; continue; }
    std::string bytes;  // UTF-16BE, como pide IMAP (RFC 3501 5.1.3)
    while (i < w.size() && (w[i] < 0x20 || w[i] >= 0x7F || w[i] == L'&')) {
      wchar_t ch = w[i];
      bytes.push_back((char)((ch >> 8) & 0xFF));
      bytes.push_back((char)(ch & 0xFF));
      i++;
    }
    std::string b64 = base64Encode(bytes);
    while (!b64.empty() && b64.back() == '=') b64.pop_back();
    for (auto& ch : b64)
      if (ch == '/') ch = ',';
    out += "&" + b64 + "-";
  }
  return out;
}

std::string ImapClient::decodeMailboxName(const std::string& imapName) {
  std::string out;
  size_t i = 0;
  while (i < imapName.size()) {
    if (imapName[i] == '&') {
      size_t end = imapName.find('-', i);
      if (end == std::string::npos) { out += imapName.substr(i); break; }
      std::string b64 = imapName.substr(i + 1, end - i - 1);
      if (b64.empty()) { out += "&"; i = end + 1; continue; }
      for (auto& ch : b64)
        if (ch == ',') ch = '/';
      while (b64.size() % 4) b64.push_back('=');
      std::string bytes;
      base64Decode(b64, bytes);
      out += toUtf8(bytes, "utf-16be");
      i = end + 1;
      continue;
    }
    out.push_back(imapName[i]);
    i++;
  }
  return out;
}

}  // namespace correo
