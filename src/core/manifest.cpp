#include "manifest.h"

#include <cstdlib>
#include <map>
#include <vector>

#include "util.h"

namespace correo {
namespace {

// Parser minimo de un objeto JSON plano de cadenas y numeros. No acepta
// arreglos ni objetos anidados: el manifiesto no los necesita.
struct JsonReader {
  const std::string& s;
  size_t i = 0;
  std::string err;

  explicit JsonReader(const std::string& text) : s(text) {}

  void skip() {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) i++;
  }
  bool eat(char c) {
    skip();
    if (i < s.size() && s[i] == c) {
      i++;
      return true;
    }
    return false;
  }
  bool parseString(std::string& out) {
    if (!eat('"')) return false;
    out.clear();
    while (i < s.size()) {
      char c = s[i++];
      if (c == '"') return true;
      if (c == '\\') {
        if (i >= s.size()) return false;
        char e = s[i++];
        switch (e) {
          case '"': out.push_back('"'); break;
          case '\\': out.push_back('\\'); break;
          case '/': out.push_back('/'); break;
          case 'b': out.push_back('\b'); break;
          case 'f': out.push_back('\f'); break;
          case 'n': out.push_back('\n'); break;
          case 'r': out.push_back('\r'); break;
          case 't': out.push_back('\t'); break;
          case 'u': {
            if (i + 4 > s.size()) return false;
            unsigned code = (unsigned)strtoul(s.substr(i, 4).c_str(), nullptr, 16);
            i += 4;
            // Solo el rango basico: el manifiesto no usa emojis.
            if (code < 0x80) {
              out.push_back((char)code);
            } else if (code < 0x800) {
              out.push_back((char)(0xC0 | (code >> 6)));
              out.push_back((char)(0x80 | (code & 0x3F)));
            } else {
              out.push_back((char)(0xE0 | (code >> 12)));
              out.push_back((char)(0x80 | ((code >> 6) & 0x3F)));
              out.push_back((char)(0x80 | (code & 0x3F)));
            }
            break;
          }
          default: return false;
        }
        continue;
      }
      out.push_back(c);
    }
    return false;
  }
  bool parseNumber(long long& out) {
    skip();
    size_t start = i;
    if (i < s.size() && (s[i] == '-' || s[i] == '+')) i++;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') i++;
    if (i == start) return false;
    std::string num = s.substr(start, i - start);
    char* end = nullptr;
    out = strtoll(num.c_str(), &end, 10);
    return end && *end == '\0';
  }
};

}  // namespace

bool parseUpdateManifest(const std::string& json, UpdateManifest& out, std::string& err) {
  out = UpdateManifest();
  if (json.size() > 64 * 1024) {
    err = "el archivo de actualizaciones es demasiado grande";
    return false;
  }
  JsonReader r(json);
  std::map<std::string, std::string> texto;
  std::map<std::string, long long> numeros;
  if (!r.eat('{')) {
    err = "el archivo de actualizaciones no es un objeto JSON";
    return false;
  }
  if (!r.eat('}')) {
    while (true) {
      std::string clave;
      if (!r.parseString(clave)) {
        err = "clave no valida en el archivo de actualizaciones";
        return false;
      }
      if (!r.eat(':')) {
        err = "falta ':' en el archivo de actualizaciones";
        return false;
      }
      r.skip();
      if (r.i < json.size() && json[r.i] == '"') {
        std::string v;
        if (!r.parseString(v)) {
          err = "texto no valido en el archivo de actualizaciones";
          return false;
        }
        texto[clave] = v;
      } else {
        long long n = 0;
        if (!r.parseNumber(n)) {
          err = "valor no valido en el archivo de actualizaciones";
          return false;
        }
        numeros[clave] = n;
      }
      if (r.eat(',')) continue;
      if (r.eat('}')) break;
      err = "el archivo de actualizaciones no cierra bien";
      return false;
    }
  }
  r.skip();
  if (r.i != json.size()) {
    err = "sobra contenido despues del archivo de actualizaciones";
    return false;
  }

  if (!texto.count("version") || !texto.count("url") || !texto.count("sha256")) {
    err = "al archivo de actualizaciones le falta version, url o sha256";
    return false;
  }
  if (!numeros.count("size")) {
    err = "al archivo de actualizaciones le falta el tamano";
    return false;
  }
  out.version = trim(texto["version"]);
  out.url = trim(texto["url"]);
  out.sha256 = toLower(trim(texto["sha256"]));
  out.size = numeros["size"];
  if (texto.count("notas")) out.notas = texto["notas"];

  if (out.version.empty() || out.version.size() > 32) {
    err = "la version del archivo de actualizaciones no es valida";
    return false;
  }
  for (char c : out.version) {
    if (!((c >= '0' && c <= '9') || c == '.')) {
      err = "la version solo puede tener numeros y puntos";
      return false;
    }
  }
  if (!urlIsHttps(out.url)) {
    err = "la direccion del instalador no es https";
    return false;
  }
  if (!isHexSha256(out.sha256)) {
    err = "el sha256 del archivo de actualizaciones no es valido";
    return false;
  }
  if (out.size <= 0 || out.size > 300LL * 1024 * 1024) {
    err = "el tamano del instalador no es razonable";
    return false;
  }
  return true;
}

int compareVersions(const std::string& a, const std::string& b) {
  std::vector<long> va, vb;
  auto part = [](const std::string& s, std::vector<long>& v) {
    std::string cur;
    for (size_t i = 0; i <= s.size(); i++) {
      if (i == s.size() || s[i] == '.') {
        v.push_back(cur.empty() ? 0 : strtol(cur.c_str(), nullptr, 10));
        cur.clear();
      } else if (s[i] >= '0' && s[i] <= '9') {
        cur.push_back(s[i]);
      } else {
        cur.clear();
      }
    }
  };
  part(a, va);
  part(b, vb);
  size_t n = va.size() > vb.size() ? va.size() : vb.size();
  for (size_t i = 0; i < n; i++) {
    long x = i < va.size() ? va[i] : 0;
    long y = i < vb.size() ? vb[i] : 0;
    if (x != y) return x < y ? -1 : 1;
  }
  return 0;
}

bool urlIsHttps(const std::string& url) {
  std::string low = toLower(url);
  return low.size() > 8 && low.compare(0, 8, "https://") == 0;
}

std::string urlHost(const std::string& url) {
  if (!urlIsHttps(url)) return std::string();
  size_t start = 8;
  size_t end = url.find_first_of("/?#", start);
  std::string authority = url.substr(start, end == std::string::npos ? std::string::npos : end - start);
  size_t at = authority.rfind('@');
  if (at != std::string::npos) authority = authority.substr(at + 1);
  size_t colon = authority.find(':');
  if (colon != std::string::npos) authority = authority.substr(0, colon);
  if (authority.empty() || authority.find(' ') != std::string::npos) return std::string();
  return toLower(authority);
}

bool isHexSha256(const std::string& s) {
  if (s.size() != 64) return false;
  for (char c : s) {
    bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    if (!ok) return false;
  }
  return true;
}

}  // namespace correo
