#include "account.h"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

#include "util.h"

#ifdef _WIN32
#include <windows.h>
#include <wincrypt.h>
#pragma comment(lib, "crypt32.lib")
#endif

namespace correo {

bool Account::isGmail() const {
  return iEndsWith(email, "@gmail.com") || iEndsWith(email, "@googlemail.com") ||
         iEndsWith(imapHost, "gmail.com");
}

Account Account::newForEmail(const std::string& email) {
  Account a;
  a.email = email;
  a.name = email;
  a.user = email;
  size_t at = email.find('@');
  std::string domain = at == std::string::npos ? "" : email.substr(at + 1);
  if (iEndsWith(domain, "gmail.com") || iEndsWith(domain, "googlemail.com")) {
    a.imapHost = "imap.gmail.com";
    a.imapPort = 993;
    a.imapTls = true;
    a.smtpHost = "smtp.gmail.com";
    a.smtpPort = 465;
    a.smtpTls = true;
    a.smtpStartTls = false;
    a.sentFolder = "[Gmail]/Enviados";
    a.draftsFolder = "[Gmail]/Borradores";
    a.trashFolder = "[Gmail]/Papelera";
  } else if (!domain.empty()) {
    a.imapHost = "mail." + domain;
    a.imapPort = 993;
    a.imapTls = true;
    a.smtpHost = "mail." + domain;
    a.smtpPort = 465;
    a.smtpTls = true;
    a.smtpStartTls = false;
  }
  return a;
}

std::string configDirectory() {
#ifdef _WIN32
  const char* appdata = getenv("APPDATA");
  std::string base = appdata ? appdata : ".";
  return base + "\\OL Producciones Correo";
#else
  const char* home = getenv("HOME");
  std::string base = home ? home : ".";
  return base + "/.config/ol-producciones-correo";
#endif
}

std::string configFilePath() {
#ifdef _WIN32
  return configDirectory() + "\\cuentas.ini";
#else
  return configDirectory() + "/cuentas.ini";
#endif
}

bool secretIsProtected() {
#ifdef _WIN32
  return true;
#else
  return false;
#endif
}

std::string protectSecret(const std::string& plain) {
#ifdef _WIN32
  DATA_BLOB in;
  in.pbData = (BYTE*)plain.data();
  in.cbData = (DWORD)plain.size();
  DATA_BLOB out;
  if (CryptProtectData(&in, L"OL Producciones Correo", nullptr, nullptr, nullptr, 0, &out)) {
    std::string enc((char*)out.pbData, out.cbData);
    LocalFree(out.pbData);
    return "dpapi:" + base64Encode(enc);
  }
  return std::string();
#else
  return "plain:" + base64Encode(plain);
#endif
}

std::string unprotectSecret(const std::string& stored) {
  if (stored.rfind("plain:", 0) == 0) {
    std::string out;
    base64Decode(stored.substr(6), out);
    return out;
  }
  if (stored.rfind("dpapi:", 0) == 0) {
#ifdef _WIN32
    std::string enc;
    base64Decode(stored.substr(6), enc);
    DATA_BLOB in;
    in.pbData = (BYTE*)enc.data();
    in.cbData = (DWORD)enc.size();
    DATA_BLOB out;
    if (CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, 0, &out)) {
      std::string plain((char*)out.pbData, out.cbData);
      LocalFree(out.pbData);
      return plain;
    }
#endif
    return std::string();
  }
  return stored;
}

static void writeKV(std::ostream& os, const char* k, const std::string& v) {
  std::string clean;
  for (char c : v) {
    if (c == '\r' || c == '\n') continue;
    clean.push_back(c);
  }
  os << k << "=" << clean << "\n";
}

bool loadConfig(AppConfig& cfg, std::string& err) {
  return loadConfigFrom(configFilePath(), cfg, err);
}

bool saveConfig(const AppConfig& cfg, std::string& err) {
  std::string dir = configDirectory();
#ifdef _WIN32
  CreateDirectoryA(dir.c_str(), nullptr);
#else
  std::string cmd = "mkdir -p '" + dir + "'";
  if (system(cmd.c_str()) != 0) { /* se intenta escribir igual */ }
#endif
  return saveConfigTo(configFilePath(), cfg, err);
}

bool saveConfigTo(const std::string& path, const AppConfig& cfg, std::string& err) {
  std::ofstream os(path.c_str(), std::ios::binary | std::ios::trunc);
  if (!os) {
    err = "No se pudo guardar la configuracion en " + path;
    return false;
  }
  os << "[general]\n";
  writeKV(os, "downloadDir", cfg.downloadDir);
  writeKV(os, "autoUpdate", std::to_string(cfg.autoUpdate));
  writeKV(os, "lastUpdateCheck", std::to_string(cfg.lastUpdateCheck));
  os << "\n";
  for (const auto& a : cfg.accounts) {
    os << "[cuenta]\n";
    writeKV(os, "id", a.id);
    writeKV(os, "name", a.name);
    writeKV(os, "email", a.email);
    writeKV(os, "imapHost", a.imapHost);
    writeKV(os, "imapPort", std::to_string(a.imapPort));
    writeKV(os, "imapTls", a.imapTls ? "1" : "0");
    writeKV(os, "smtpHost", a.smtpHost);
    writeKV(os, "smtpPort", std::to_string(a.smtpPort));
    writeKV(os, "smtpTls", a.smtpTls ? "1" : "0");
    writeKV(os, "smtpStartTls", a.smtpStartTls ? "1" : "0");
    writeKV(os, "user", a.user);
    writeKV(os, "pass", protectSecret(a.password));
    writeKV(os, "oauth", a.useOAuth ? "1" : "0");
    writeKV(os, "refresh", protectSecret(a.oauthRefreshToken));
    writeKV(os, "sentFolder", a.sentFolder);
    writeKV(os, "draftsFolder", a.draftsFolder);
    writeKV(os, "trashFolder", a.trashFolder);
    os << "\n";
  }
  os.close();
  return true;
}

bool loadConfigFrom(const std::string& path, AppConfig& cfg, std::string& err) {
  cfg = AppConfig();
  std::ifstream is(path.c_str(), std::ios::binary);
  if (!is) return true;
  std::string line;
  Account cur;
  bool inAccount = false;
  auto flush = [&]() {
    if (inAccount && !cur.email.empty()) cfg.accounts.push_back(cur);
    cur = Account();
  };
  while (std::getline(is, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::string t = trim(line);
    if (t.empty() || t[0] == '#' || t[0] == ';') continue;
    if (t == "[cuenta]") { flush(); inAccount = true; continue; }
    if (t == "[general]") { flush(); inAccount = false; continue; }
    size_t eq = t.find('=');
    if (eq == std::string::npos) continue;
    std::string k = trim(t.substr(0, eq));
    std::string v = trim(t.substr(eq + 1));
    if (inAccount) {
      if (k == "id") cur.id = v;
      else if (k == "name") cur.name = v;
      else if (k == "email") cur.email = v;
      else if (k == "imapHost") cur.imapHost = v;
      else if (k == "imapPort") cur.imapPort = atoi(v.c_str());
      else if (k == "imapTls") cur.imapTls = (v == "1");
      else if (k == "smtpHost") cur.smtpHost = v;
      else if (k == "smtpPort") cur.smtpPort = atoi(v.c_str());
      else if (k == "smtpTls") cur.smtpTls = (v == "1");
      else if (k == "smtpStartTls") cur.smtpStartTls = (v == "1");
      else if (k == "user") cur.user = v;
      else if (k == "pass") cur.password = unprotectSecret(v);
      else if (k == "oauth") cur.useOAuth = (v == "1");
      else if (k == "refresh") cur.oauthRefreshToken = unprotectSecret(v);
      else if (k == "sentFolder") cur.sentFolder = v;
      else if (k == "draftsFolder") cur.draftsFolder = v;
      else if (k == "trashFolder") cur.trashFolder = v;
    } else {
      if (k == "downloadDir") cfg.downloadDir = v;
      else if (k == "autoUpdate") cfg.autoUpdate = atoi(v.c_str());
      else if (k == "lastUpdateCheck") cfg.lastUpdateCheck = atoll(v.c_str());
    }
  }
  flush();
  (void)err;
  return true;
}

}  // namespace correo
