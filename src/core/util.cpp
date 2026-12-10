#include <cstdlib>
#include "util.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#endif

namespace correo {

std::string trim(const std::string& s) {
  size_t b = 0, e = s.size();
  while (b < e && (unsigned char)s[b] <= ' ') b++;
  while (e > b && (unsigned char)s[e - 1] <= ' ') e--;
  return s.substr(b, e - b);
}

std::string trimRight(const std::string& s) {
  size_t e = s.size();
  while (e > 0 && (unsigned char)s[e - 1] <= ' ') e--;
  return s.substr(0, e);
}

std::string toLower(const std::string& s) {
  std::string r = s;
  for (auto& c : r) c = (char)std::tolower((unsigned char)c);
  return r;
}

bool iequals(const std::string& a, const std::string& b) {
  return a.size() == b.size() && toLower(a) == toLower(b);
}

bool iStartsWith(const std::string& s, const std::string& p) {
  return s.size() >= p.size() && toLower(s.substr(0, p.size())) == toLower(p);
}

bool iEndsWith(const std::string& s, const std::string& p) {
  return s.size() >= p.size() && toLower(s.substr(s.size() - p.size())) == toLower(p);
}

std::vector<std::string> split(const std::string& s, char sep) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == sep) { out.push_back(cur); cur.clear(); }
    else cur.push_back(c);
  }
  out.push_back(cur);
  return out;
}

std::string join(const std::vector<std::string>& v, const std::string& sep) {
  std::string r;
  for (size_t i = 0; i < v.size(); i++) {
    if (i) r += sep;
    r += v[i];
  }
  return r;
}

std::string replaceAll(const std::string& s, const std::string& from, const std::string& to) {
  if (from.empty()) return s;
  std::string r;
  size_t pos = 0;
  while (true) {
    size_t f = s.find(from, pos);
    if (f == std::string::npos) { r.append(s, pos, std::string::npos); break; }
    r.append(s, pos, f - pos);
    r += to;
    pos = f + from.size();
  }
  return r;
}

bool isAscii(const std::string& s) {
  for (unsigned char c : s)
    if (c >= 0x80) return false;
  return true;
}

// ---------------- base64 ----------------
static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64Encode(const std::string& in) {
  std::string out;
  out.reserve((in.size() + 2) / 3 * 4);
  size_t i = 0;
  while (i + 2 < in.size()) {
    uint32_t n = ((unsigned char)in[i] << 16) | ((unsigned char)in[i + 1] << 8) | (unsigned char)in[i + 2];
    out += kB64[(n >> 18) & 63];
    out += kB64[(n >> 12) & 63];
    out += kB64[(n >> 6) & 63];
    out += kB64[n & 63];
    i += 3;
  }
  if (i + 1 == in.size()) {
    uint32_t n = (unsigned char)in[i] << 16;
    out += kB64[(n >> 18) & 63];
    out += kB64[(n >> 12) & 63];
    out += "==";
  } else if (i + 2 == in.size()) {
    uint32_t n = ((unsigned char)in[i] << 16) | ((unsigned char)in[i + 1] << 8);
    out += kB64[(n >> 18) & 63];
    out += kB64[(n >> 12) & 63];
    out += kB64[(n >> 6) & 63];
    out += '=';
  }
  return out;
}

bool base64Decode(const std::string& in, std::string& out) {
  out.clear();
  int val = 0, bits = 0;
  for (char c : in) {
    if (c == '=' ) break;
    int d;
    if (c >= 'A' && c <= 'Z') d = c - 'A';
    else if (c >= 'a' && c <= 'z') d = c - 'a' + 26;
    else if (c >= '0' && c <= '9') d = c - '0' + 52;
    else if (c == '+') d = 62;
    else if (c == '/') d = 63;
    else continue;  // ignora espacios y saltos de linea
    val = (val << 6) | d;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back((char)((val >> bits) & 0xFF));
    }
  }
  return true;
}

std::string base64EncodeWrapped(const std::string& in, size_t width) {
  std::string b = base64Encode(in);
  if (width == 0) return b;
  std::string out;
  for (size_t i = 0; i < b.size(); i += width) {
    out += b.substr(i, width);
    out += "\r\n";
  }
  return out;
}

// ---------------- quoted-printable ----------------
static int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

std::string qpDecode(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  for (size_t i = 0; i < in.size(); i++) {
    char c = in[i];
    if (c == '=') {
      if (i + 1 < in.size() && in[i + 1] == '\n') { i += 1; continue; }
      if (i + 2 < in.size() && in[i + 1] == '\r' && in[i + 2] == '\n') { i += 2; continue; }
      if (i + 2 < in.size()) {
        int h = hexVal(in[i + 1]), l = hexVal(in[i + 2]);
        if (h >= 0 && l >= 0) {
          out.push_back((char)(h * 16 + l));
          i += 2;
          continue;
        }
      }
      out.push_back(c);
    } else {
      out.push_back(c);
    }
  }
  return out;
}

std::string qpEncode(const std::string& in) {
  std::string out;
  size_t lineLen = 0;
  auto put = [&](const std::string& tok) {
    if (lineLen + tok.size() > 72) { out += "=\r\n"; lineLen = 0; }
    out += tok;
    lineLen += tok.size();
  };
  for (size_t i = 0; i < in.size(); i++) {
    unsigned char c = (unsigned char)in[i];
    if (c == '\r') continue;
    if (c == '\n') { out += "\r\n"; lineLen = 0; continue; }
    if ((c >= 33 && c <= 60) || (c >= 62 && c <= 126)) {
      put(std::string(1, (char)c));
    } else if (c == ' ' || c == '\t') {
      bool atEol = (i + 1 >= in.size()) || in[i + 1] == '\r' || in[i + 1] == '\n';
      if (atEol) {
        char buf[8];
        snprintf(buf, sizeof buf, "=%02X", c);
        put(buf);
      } else {
        put(std::string(1, (char)c));
      }
    } else {
      char buf[8];
      snprintf(buf, sizeof buf, "=%02X", c);
      put(buf);
    }
  }
  return out;
}

// ---------------- RFC 2047 ----------------
static std::string decodeOneWord(const std::string& charset, char enc, const std::string& payload) {
  std::string bytes;
  if (enc == 'B' || enc == 'b') {
    base64Decode(payload, bytes);
  } else {
    std::string tmp;
    for (size_t i = 0; i < payload.size(); i++) {
      if (payload[i] == '_') tmp.push_back(' ');
      else tmp.push_back(payload[i]);
    }
    bytes = qpDecode(tmp);
  }
  return toUtf8(bytes, charset);
}

std::string decodeRfc2047(const std::string& in) {
  std::string out;
  size_t i = 0;
  while (i < in.size()) {
    if (in[i] == '=' && i + 1 < in.size() && in[i + 1] == '?') {
      size_t q1 = in.find('?', i + 2);
      if (q1 != std::string::npos) {
        size_t q2 = in.find('?', q1 + 1);
        if (q2 != std::string::npos && q2 + 1 < in.size()) {
          size_t end = in.find("?=", q2 + 1);
          if (end != std::string::npos) {
            std::string charset = in.substr(i + 2, q1 - i - 2);
            char enc = (q1 + 1 < in.size()) ? in[q1 + 1] : 'B';
            std::string payload = in.substr(q2 + 1, end - q2 - 1);
            out += decodeOneWord(charset, enc, payload);
            i = end + 2;
            // une palabras codificadas contiguas separadas solo por espacios
            size_t save = i;
            while (i < in.size() && (in[i] == ' ' || in[i] == '\t')) i++;
            if (!(i + 1 < in.size() && in[i] == '=' && in[i + 1] == '?')) i = save;
            continue;
          }
        }
      }
    }
    out.push_back(in[i]);
    i++;
  }
  return out;
}

std::string encodeRfc2047(const std::string& utf8) {
  if (isAscii(utf8)) return utf8;
  std::string b = base64Encode(utf8);
  std::string out;
  // Trocea en palabras codificadas de 45 bytes utiles como maximo.
  size_t pos = 0;
  while (pos < b.size()) {
    size_t n = std::min<size_t>(60, b.size() - pos);
    std::string chunk = b.substr(pos, n);
    if (!out.empty()) out += "\r\n ";
    out += "=?UTF-8?B?" + chunk + "?=";
    pos += n;
  }
  return out;
}

// ---------------- charsets ----------------
static const uint16_t kCp1252High[32] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039,
    0x0152, 0x008D, 0x017D, 0x008F, 0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178};

static void appendUtf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out.push_back((char)cp);
  } else if (cp < 0x800) {
    out.push_back((char)(0xC0 | (cp >> 6)));
    out.push_back((char)(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out.push_back((char)(0xE0 | (cp >> 12)));
    out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back((char)(0x80 | (cp & 0x3F)));
  } else {
    out.push_back((char)(0xF0 | (cp >> 18)));
    out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back((char)(0x80 | (cp & 0x3F)));
  }
}

std::string toUtf8(const std::string& bytes, const std::string& charsetIn) {
  std::string cs = toLower(trim(charsetIn));
  if (cs.empty() || cs == "utf-8" || cs == "utf8" || cs == "us-ascii" || cs == "ascii")
    return sanitizeUtf8(bytes);
  if (cs == "utf-16be" || cs == "utf-16" || cs == "utf16" || cs == "utf-16le") {
    std::string out16;
    bool be = (cs != "utf-16le");
    for (size_t i = 0; i + 1 < bytes.size(); i += 2) {
      uint16_t u = be ? (uint16_t)(((unsigned char)bytes[i] << 8) | (unsigned char)bytes[i + 1])
                      : (uint16_t)(((unsigned char)bytes[i + 1] << 8) | (unsigned char)bytes[i]);
      appendUtf8(out16, u);
    }
    return out16;
  }
  bool cp1252 = (cs == "windows-1252" || cs == "cp1252" || cs == "windows1252");
  std::string out;
  out.reserve(bytes.size());
  for (unsigned char c : bytes) {
    if (c < 0x80) {
      out.push_back((char)c);
    } else if (cp1252 && c >= 0x80 && c <= 0x9F) {
      appendUtf8(out, kCp1252High[c - 0x80]);
    } else {
      appendUtf8(out, c);  // latin1 / iso-8859-1
    }
  }
  return out;
}

std::string sanitizeUtf8(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  size_t i = 0;
  while (i < s.size()) {
    unsigned char c = (unsigned char)s[i];
    int need = 0;
    uint32_t cp = 0;
    if (c < 0x80) { out.push_back((char)c); i++; continue; }
    else if ((c & 0xE0) == 0xC0) { need = 1; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { need = 2; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { need = 3; cp = c & 0x07; }
    else { appendUtf8(out, 0xFFFD); i++; continue; }
    if (i + need >= s.size()) { appendUtf8(out, 0xFFFD); i++; continue; }
    bool ok = true;
    for (int k = 1; k <= need; k++) {
      unsigned char cc = (unsigned char)s[i + k];
      if ((cc & 0xC0) != 0x80) { ok = false; break; }
      cp = (cp << 6) | (cc & 0x3F);
    }
    if (!ok) { appendUtf8(out, 0xFFFD); i++; continue; }
    appendUtf8(out, cp);
    i += need + 1;
  }
  return out;
}

// ---------------- UTF-16 ----------------
#ifdef _WIN32
std::wstring utf8ToWide(const std::string& s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
  std::wstring w(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
  return w;
}

std::string wideToUtf8(const std::wstring& w) {
  if (w.empty()) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
  return s;
}
#else
static uint32_t utf8Next(const std::string& s, size_t& i) {
  unsigned char c = (unsigned char)s[i];
  if (c < 0x80) { i++; return c; }
  int need = 0; uint32_t cp = 0;
  if ((c & 0xE0) == 0xC0) { need = 1; cp = c & 0x1F; }
  else if ((c & 0xF0) == 0xE0) { need = 2; cp = c & 0x0F; }
  else if ((c & 0xF8) == 0xF0) { need = 3; cp = c & 0x07; }
  else { i++; return 0xFFFD; }
  if (i + need >= s.size()) { i++; return 0xFFFD; }
  for (int k = 1; k <= need; k++) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
  i += need + 1;
  return cp;
}

std::wstring utf8ToWide(const std::string& s) {
  std::wstring w;
  size_t i = 0;
  while (i < s.size()) {
    uint32_t cp = utf8Next(s, i);
    if (sizeof(wchar_t) == 2 && cp > 0xFFFF) {
      cp -= 0x10000;
      w.push_back((wchar_t)(0xD800 + (cp >> 10)));
      w.push_back((wchar_t)(0xDC00 + (cp & 0x3FF)));
    } else {
      w.push_back((wchar_t)cp);
    }
  }
  return w;
}

std::string wideToUtf8(const std::wstring& w) {
  std::string out;
  for (wchar_t wc : w) appendUtf8(out, (uint32_t)wc);
  return out;
}
#endif

// ---------------- HTML ----------------
std::string decodeHtmlEntities(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] != '&') { out.push_back(s[i]); continue; }
    size_t semi = s.find(';', i);
    if (semi == std::string::npos || semi - i > 10) { out.push_back(s[i]); continue; }
    std::string ent = s.substr(i + 1, semi - i - 1);
    if (ent == "amp") out += "&";
    else if (ent == "lt") out += "<";
    else if (ent == "gt") out += ">";
    else if (ent == "quot") out += "\"";
    else if (ent == "apos") out += "'";
    else if (ent == "nbsp") out += " ";
    else if (!ent.empty() && ent[0] == '#') {
      uint32_t cp = 0;
      if (ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X')) cp = (uint32_t)strtoul(ent.c_str() + 2, nullptr, 16);
      else cp = (uint32_t)strtoul(ent.c_str() + 1, nullptr, 10);
      if (cp) appendUtf8(out, cp);
    } else {
      out += "&" + ent + ";";
    }
    i = semi;
  }
  return out;
}

std::string htmlToText(const std::string& html) {
  std::string s;
  std::string low = toLower(html);
  // quita script y style
  size_t pos = 0;
  while (true) {
    size_t a = low.find("<script", pos);
    size_t b = low.find("<style", pos);
    size_t start = std::min(a == std::string::npos ? low.size() : a, b == std::string::npos ? low.size() : b);
    if (start >= low.size()) { s.append(html, pos, std::string::npos); break; }
    s.append(html, pos, start - pos);
    std::string tag = low.compare(start, 7, "<script") == 0 ? "</script>" : "</style>";
    size_t end = low.find(tag, start);
    if (end == std::string::npos) break;
    pos = end + tag.size();
  }
  std::string out;
  std::string t = toLower(s);
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '<') {
      size_t end = s.find('>', i);
      if (end == std::string::npos) break;
      std::string tag = toLower(trim(s.substr(i + 1, end - i - 1)));
      bool block = false;
      for (const char* name : {"br", "p", "/p", "div", "/div", "tr", "/tr", "li", "/li", "h1", "/h1",
                               "h2", "/h2", "h3", "/h3", "h4", "/h4", "table", "/table", "hr", "/hr",
                               "blockquote", "/blockquote", "pre", "/pre"})
        if (tag == name || iStartsWith(tag, std::string(name) + " ") || iStartsWith(tag, std::string(name) + "/")) { block = true; break; }
      if (block) {
        if (out.size() && out.back() != '\n') out.push_back('\n');
        if (tag == "br" || tag == "/p" || tag == "/div" || tag == "/tr" || tag == "/li") out.push_back('\n');
      }
      i = end;
      continue;
    }
    out.push_back(s[i]);
  }
  out = decodeHtmlEntities(out);
  // normaliza espacios y lineas en blanco
  std::string norm;
  int blank = 0;
  std::string line;
  std::istringstream iss(out);
  while (std::getline(iss, line)) {
    line = trimRight(line);
    // colapsa espacios internos repetidos conservando sangria simple
    std::string compact;
    bool prevSpace = false;
    for (char c : line) {
      if (c == ' ' || c == '\t' || c == '\r') {
        if (!prevSpace) compact.push_back(' ');
        prevSpace = true;
      } else { compact.push_back(c); prevSpace = false; }
    }
    compact = trim(compact);
    if (compact.empty()) { blank++; continue; }
    if (!norm.empty() && blank > 0) norm.push_back('\n');
    blank = 0;
    norm += compact;
    norm.push_back('\n');
  }
  return trimRight(norm);
}

// ---------------- fechas ----------------
static int monthFromName(const std::string& m) {
  static const char* names[] = {"jan", "feb", "mar", "apr", "may", "jun",
                                "jul", "aug", "sep", "oct", "nov", "dec"};
  std::string l = toLower(m.substr(0, 3));
  for (int i = 0; i < 12; i++)
    if (l == names[i]) return i + 1;
  return 0;
}

std::time_t parseRfc5322Date(const std::string& in) {
  std::string s = in;
  size_t comma = s.find(',');
  if (comma != std::string::npos) s = s.substr(comma + 1);
  std::istringstream iss(s);
  std::vector<std::string> tok;
  std::string w;
  while (iss >> w) tok.push_back(w);
  if (tok.size() < 3) return 0;
  int day = atoi(tok[0].c_str());
  int mon = monthFromName(tok[1]);
  int year = atoi(tok[2].c_str());
  if (year < 100) year += (year < 70 ? 2000 : 1900);
  if (day <= 0 || mon == 0 || year <= 0) return 0;
  int hh = 0, mm = 0, ss = 0;
  int tzOffMin = 0;
  for (size_t i = 3; i < tok.size(); i++) {
    if (tok[i].find(':') != std::string::npos) {
      sscanf(tok[i].c_str(), "%d:%d:%d", &hh, &mm, &ss);
    } else if (!tok[i].empty() && (tok[i][0] == '+' || tok[i][0] == '-')) {
      int v = atoi(tok[i].c_str() + 1);
      int sign = tok[i][0] == '-' ? -1 : 1;
      tzOffMin = sign * ((v / 100) * 60 + (v % 100));
    } else if (tok[i].size() == 3 && (tok[i][0] == 'G' || tok[i][0] == 'U' || tok[i][0] == 'E' || tok[i][0] == 'C' || tok[i][0] == 'P' || tok[i][0] == 'M')) {
      // zonas con nombre: se ignoran (se asume UTC+0)
    }
  }
  struct tm tmv;
  memset(&tmv, 0, sizeof tmv);
  tmv.tm_year = year - 1900;
  tmv.tm_mon = mon - 1;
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
  return t - tzOffMin * 60;
}

std::string formatDateLocal(std::time_t t, bool withTime) {
  if (t <= 0) return "";
  struct tm tmv;
#ifdef _WIN32
  localtime_s(&tmv, &t);
#else
  localtime_r(&t, &tmv);
#endif
  char buf[64];
  strftime(buf, sizeof buf, withTime ? "%d/%m/%Y %H:%M" : "%d/%m/%Y", &tmv);
  return buf;
}

std::string rfc5322DateNow() {
  time_t now = time(nullptr);
  struct tm tmv;
#ifdef _WIN32
  gmtime_s(&tmv, &now);
#else
  gmtime_r(&now, &tmv);
#endif
  static const char* days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char* mons[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                               "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  char buf[64];
  snprintf(buf, sizeof buf, "%s, %02d %s %04d %02d:%02d:%02d +0000", days[tmv.tm_wday], tmv.tm_mday,
           mons[tmv.tm_mon], tmv.tm_year + 1900, tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
  return buf;
}

std::string fileSizeText(uint32_t bytes) {
  char buf[64];
  if (bytes < 1024) snprintf(buf, sizeof buf, "%u B", bytes);
  else if (bytes < 1024u * 1024u) snprintf(buf, sizeof buf, "%.1f KB", bytes / 1024.0);
  else snprintf(buf, sizeof buf, "%.1f MB", bytes / (1024.0 * 1024.0));
  return buf;
}

// ---------------- encabezados ----------------
std::string foldHeader(const std::string& name, const std::string& value, size_t width) {
  std::string line = name + ": " + value;
  if (line.size() <= width) return line + "\r\n";
  std::string out;
  std::string cur = name + ": ";
  std::istringstream iss(value);
  std::string word;
  bool first = true;
  while (iss >> word) {
    if (!first && cur.size() + 1 + word.size() > width) {
      out += cur + "\r\n";
      cur = " ";
    }
    if (!first && cur.size() > 1) cur += " ";
    else if (!first) cur += " ";
    cur += word;
    first = false;
  }
  out += cur + "\r\n";
  return out;
}

std::string unfoldHeaderValue(const std::string& value) {
  std::string out;
  for (size_t i = 0; i < value.size(); i++) {
    if (value[i] == '\r' || value[i] == '\n') {
      while (i < value.size() && (value[i] == '\r' || value[i] == '\n')) i++;
      if (i < value.size() && (value[i] == ' ' || value[i] == '\t')) {
        while (i < value.size() && (value[i] == ' ' || value[i] == '\t')) i++;
        out.push_back(' ');
        i--;
        continue;
      }
      i--;
      continue;
    }
    out.push_back(value[i]);
  }
  return trim(out);
}

}  // namespace correo
