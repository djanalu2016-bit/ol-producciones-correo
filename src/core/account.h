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
  // Entrada con la cuenta de Google en vez de contrasena.
  bool useOAuth = false;
  // Permiso de larga duracion, guardado cifrado con la proteccion de Windows.
  std::string oauthRefreshToken;
  // Permiso de corta duracion ya obtenido. No se guarda en el archivo.
  std::string oauthAccessToken;
  long long oauthExpiresAt = 0;
  std::string sentFolder = "Sent";
  std::string draftsFolder = "Drafts";
  std::string trashFolder = "Trash";

  bool isGmail() const;
  static Account newForEmail(const std::string& email);
};

struct AppConfig {
  std::vector<Account> accounts;
  std::string downloadDir;
  // 0: no buscar actualizaciones; 1: buscar y preguntar antes de instalar;
  // 2: buscar, descargar e instalar sin preguntar.
  int autoUpdate = 1;
  // Momento de la ultima comprobacion (segundos desde 1970).
  long long lastUpdateCheck = 0;
};

std::string configDirectory();
std::string configFilePath();
bool loadConfig(AppConfig& cfg, std::string& err);
bool saveConfig(const AppConfig& cfg, std::string& err);
// Las mismas funciones sobre una ruta concreta (se usan en las pruebas).
bool loadConfigFrom(const std::string& path, AppConfig& cfg, std::string& err);
bool saveConfigTo(const std::string& path, const AppConfig& cfg, std::string& err);
std::string protectSecret(const std::string& plain);
std::string unprotectSecret(const std::string& stored);
bool secretIsProtected();

}  // namespace correo
