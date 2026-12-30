#include "oauth.h"

#include <cstdlib>
#include <ctime>
#include <random>

#include "sha256.h"
#include "util.h"

namespace correo {
namespace {

std::string base64Url(const std::string& in) {
  std::string b = base64Encode(in);
  std::string out;
  for (char c : b) {
    if (c == '+') out.push_back('-');
    else if (c == '/') out.push_back('_');
    else if (c != '=') out.push_back(c);
  }
  return out;
}

std::string urlEncode(const std::string& s) {
  static const char* hex = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : s) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
        c == '_' || c == '.' || c == '~') {
      out.push_back((char)c);
    } else {
      out.push_back('%');
      out.push_back(hex[c >> 4]);
      out.push_back(hex[c & 15]);
    }
  }
  return out;
}

// Busca un campo de texto en el JSON sin traer una biblioteca entera.
std::string campoJson(const std::string& json, const std::string& clave) {
  std::string buscado = "\"" + clave + "\"";
  size_t pos = json.find(buscado);
  if (pos == std::string::npos) return std::string();
  pos = json.find(':', pos + buscado.size());
  if (pos == std::string::npos) return std::string();
  pos++;
  while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\n' || json[pos] == '\r')) pos++;
  if (pos >= json.size() || json[pos] != '"') return std::string();
  pos++;
  std::string out;
  while (pos < json.size() && json[pos] != '"') {
    if (json[pos] == '\\' && pos + 1 < json.size()) {
      pos++;
      out.push_back(json[pos]);
    } else {
      out.push_back(json[pos]);
    }
    pos++;
  }
  return out;
}

}  // namespace

std::string oauthRandomHex(size_t bytes) {
  std::random_device rd;
  std::mt19937_64 gen(((uint64_t)rd() << 32) ^ rd());
  static const char* hex = "0123456789abcdef";
  std::string out;
  for (size_t i = 0; i < bytes; i++) {
    unsigned v = (unsigned)(gen() & 0xFF);
    out.push_back(hex[v >> 4]);
    out.push_back(hex[v & 15]);
  }
  return out;
}

std::string oauthPkceVerifier() {
  std::string raw;
  for (int i = 0; i < 4; i++) raw += oauthRandomHex(8);
  std::string v = base64Url(raw);
  if (v.size() > 128) v.resize(128);
  while (v.size() < 43) v.push_back('A');
  return v;
}

std::string oauthPkceChallenge(const std::string& verifier) {
  std::string hash = sha256Hex(verifier);
  std::string binario;
  binario.reserve(hash.size() / 2);
  for (size_t i = 0; i + 1 < hash.size(); i += 2) {
    int hi = hash[i] >= 'a' ? hash[i] - 'a' + 10 : hash[i] - '0';
    int lo = hash[i + 1] >= 'a' ? hash[i + 1] - 'a' + 10 : hash[i + 1] - '0';
    binario.push_back((char)((hi << 4) | lo));
  }
  return base64Url(binario);
}

std::string oauthAuthUrl(const std::string& clientId, const std::string& redirectUri,
                         const std::string& challenge, const std::string& state) {
  std::string url = "https://accounts.google.com/o/oauth2/v2/auth";
  url += "?client_id=" + urlEncode(clientId);
  url += "&redirect_uri=" + urlEncode(redirectUri);
  url += "&response_type=code";
  url += "&scope=" + urlEncode("https://mail.google.com/");
  url += "&code_challenge=" + urlEncode(challenge);
  url += "&code_challenge_method=S256";
  url += "&access_type=offline";
  url += "&prompt=consent";
  if (!state.empty()) url += "&state=" + urlEncode(state);
  return url;
}

bool oauthParseRedirect(const std::string& query, std::string& code, std::string& state,
                        std::string& error) {
  code.clear();
  state.clear();
  error.clear();
  for (const std::string& parte : split(query, '&')) {
    size_t igual = parte.find('=');
    if (igual == std::string::npos) continue;
    std::string clave = parte.substr(0, igual);
    std::string valor = parte.substr(igual + 1);
    std::string limpio;
    for (size_t i = 0; i < valor.size(); i++) {
      if (valor[i] == '%' && i + 2 < valor.size()) {
        auto hexValor = [](char c) {
          if (c >= '0' && c <= '9') return c - '0';
          if (c >= 'a' && c <= 'f') return c - 'a' + 10;
          if (c >= 'A' && c <= 'F') return c - 'A' + 10;
          return 0;
        };
        limpio.push_back((char)((hexValor(valor[i + 1]) << 4) | hexValor(valor[i + 2])));
        i += 2;
      } else if (valor[i] == '+') {
        limpio.push_back(' ');
      } else {
        limpio.push_back(valor[i]);
      }
    }
    if (clave == "code") code = limpio;
    else if (clave == "state") state = limpio;
    else if (clave == "error") error = limpio;
  }
  return !code.empty() || !error.empty();
}

std::string oauthExchangeBody(const std::string& clientId, const std::string& clientSecret,
                              const std::string& code, const std::string& redirectUri,
                              const std::string& verifier) {
  std::string body = "grant_type=authorization_code";
  body += "&code=" + urlEncode(code);
  body += "&client_id=" + urlEncode(clientId);
  if (!clientSecret.empty()) body += "&client_secret=" + urlEncode(clientSecret);
  body += "&redirect_uri=" + urlEncode(redirectUri);
  body += "&code_verifier=" + urlEncode(verifier);
  return body;
}

std::string oauthRefreshBody(const std::string& clientId, const std::string& clientSecret,
                             const std::string& refreshToken) {
  std::string body = "grant_type=refresh_token";
  body += "&refresh_token=" + urlEncode(refreshToken);
  body += "&client_id=" + urlEncode(clientId);
  if (!clientSecret.empty()) body += "&client_secret=" + urlEncode(clientSecret);
  return body;
}

bool oauthParseTokens(const std::string& json, OAuthTokens& out, std::string& err) {
  std::string error = campoJson(json, "error");
  if (!error.empty()) {
    std::string desc = campoJson(json, "error_description");
    err = desc.empty() ? error : (error + ": " + desc);
    return false;
  }
  out.accessToken = campoJson(json, "access_token");
  if (out.accessToken.empty()) {
    err = "la respuesta de Google no trae el permiso de acceso";
    return false;
  }
  out.tokenType = campoJson(json, "token_type");
  out.scope = campoJson(json, "scope");
  std::string refresco = campoJson(json, "refresh_token");
  if (!refresco.empty()) out.refreshToken = refresco;
  std::string vence = campoJson(json, "expires_in");
  long long segundos = vence.empty() ? 3600 : std::strtoll(vence.c_str(), nullptr, 10);
  if (segundos <= 0) segundos = 3600;
  out.expiresAt = (long long)std::time(nullptr) + segundos;
  return true;
}

std::string oauthXoauth2(const std::string& user, const std::string& accessToken) {
  std::string payload = "user=" + user + "\x01auth=Bearer " + accessToken + "\x01\x01";
  return base64Encode(payload);
}

}  // namespace correo
