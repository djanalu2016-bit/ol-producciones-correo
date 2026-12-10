// Cuentas de correo y configuracion local.
#pragma once
#include <string>
#include <vector>

namespace correo {

struct Account {
  std::string id;
  std::string name;
  std::string email;
  std::string imapHost;
  int imapPort = 993;
  bool imapTls = true;
  std::string smtpHost;
  int smtpPort = 465;
  bool smtpTls = true;
  bool smtpStartTls = false;
  std::string user;
  std::string password;
  std::string sentFolder = "Sent";
  std::string draftsFolder = "Drafts";
  std::string trashFolder = "Trash";

  bool isGmail() const;
  static Account newForEmail(const std::string& email);
};

struct AppConfig {
  std::vector<Account> accounts;
  std::string downloadDir;
};

std::string configDirectory();
std::string configFilePath();
bool loadConfig(AppConfig& cfg, std::string& err);
bool saveConfig(const AppConfig& cfg, std::string& err);
std::string protectSecret(const std::string& plain);
std::string unprotectSecret(const std::string& stored);
bool secretIsProtected();

}  // namespace correo
