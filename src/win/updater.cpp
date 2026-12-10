#include "updater.h"

#include <windows.h>
#include <winhttp.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

#include "account.h"
#include "manifest.h"
#include "sha256.h"
#include "update_pubkey.h"
#include "rsa_verify.h"
#include "util.h"

namespace correo {
namespace {

// Direccion publicada del archivo de actualizaciones. Los archivos del canal
// se publican como adjuntos de la version mas reciente del repositorio.
const char* const kUrlManifiesto =
    "https://github.com/djanalu2016-bit/ol-producciones-correo/releases/latest/download/"
    "actualizaciones.json";

const size_t kMaxManifiesto = 64 * 1024;
const size_t kMaxFirma = 8 * 1024;

struct Direccion {
  std::wstring host;
  std::wstring ruta;
  INTERNET_PORT puerto = 443;
};

bool partirDireccion(const std::wstring& url, Direccion& d, std::string& err) {
  URL_COMPONENTS uc;
  ZeroMemory(&uc, sizeof uc);
  uc.dwStructSize = sizeof uc;
  uc.dwHostNameLength = (DWORD)-1;
  uc.dwUrlPathLength = (DWORD)-1;
  uc.dwExtraInfoLength = (DWORD)-1;
  if (!WinHttpCrackUrl(url.c_str(), (DWORD)url.size(), 0, &uc)) {
    err = "la direccion de actualizaciones no se pudo leer";
    return false;
  }
  if (uc.nScheme != INTERNET_SCHEME_HTTPS) {
    err = "la direccion de actualizaciones no es https";
    return false;
  }
  if (!uc.lpszHostName || uc.dwHostNameLength == 0) {
    err = "la direccion de actualizaciones no tiene servidor";
    return false;
  }
  d.host.assign(uc.lpszHostName, uc.dwHostNameLength);
  d.ruta.assign(uc.lpszUrlPath ? uc.lpszUrlPath : L"", uc.dwUrlPathLength);
  if (uc.dwExtraInfoLength && uc.lpszExtraInfo)
    d.ruta.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
  d.puerto = uc.nPort ? uc.nPort : 443;
  return true;
}

// Pedido HTTPS con limite de tamano. Devuelve el cuerpo completo.
bool httpsGet(const std::string& urlUtf8, size_t maxBytes, std::string& salida, std::string& err) {
  salida.clear();
  if (!urlIsHttps(urlUtf8)) {
    err = "la direccion no es https";
    return false;
  }
  Direccion d;
  if (!partirDireccion(utf8ToWide(urlUtf8), d, err)) return false;

  HINTERNET sesion = WinHttpOpen(L"OL Producciones correo", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                 WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!sesion) {
    err = "no se pudo iniciar la conexion de actualizaciones";
    return false;
  }
  WinHttpSetTimeouts(sesion, 5000, 5000, 15000, 30000);
  bool ok = false;
  HINTERNET conexion = nullptr;
  HINTERNET pedido = nullptr;
  do {
    conexion = WinHttpConnect(sesion, d.host.c_str(), d.puerto, 0);
    if (!conexion) {
      err = "no se pudo conectar con el servidor de actualizaciones";
      break;
    }
    pedido = WinHttpOpenRequest(conexion, L"GET", d.ruta.c_str(), nullptr, WINHTTP_NO_REFERER,
                                WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!pedido) {
      err = "no se pudo preparar el pedido de actualizaciones";
      break;
    }
    DWORD politica = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(pedido, WINHTTP_OPTION_REDIRECT_POLICY, &politica, sizeof politica);
    if (!WinHttpSendRequest(pedido, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0,
                            0)) {
      err = "no se pudo pedir el archivo de actualizaciones";
      break;
    }
    if (!WinHttpReceiveResponse(pedido, nullptr)) {
      err = "el servidor de actualizaciones no respondio";
      break;
    }
    DWORD codigo = 0;
    DWORD tam = sizeof codigo;
    if (!WinHttpQueryHeaders(pedido, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &codigo, &tam, WINHTTP_NO_HEADER_INDEX)) {
      err = "no se pudo leer la respuesta del servidor de actualizaciones";
      break;
    }
    if (codigo != 200) {
      err = "el servidor de actualizaciones respondio con codigo " + std::to_string((int)codigo);
      break;
    }
    while (true) {
      DWORD disponibles = 0;
      if (!WinHttpQueryDataAvailable(pedido, &disponibles)) {
        err = "se corto la descarga del archivo de actualizaciones";
        break;
      }
      if (disponibles == 0) break;
      char buf[16384];
      DWORD leidos = 0;
      DWORD pedir = disponibles < sizeof buf ? disponibles : (DWORD)sizeof buf;
      if (!WinHttpReadData(pedido, buf, pedir, &leidos)) {
        err = "se corto la lectura del archivo de actualizaciones";
        break;
      }
      if (leidos == 0) break;
      if (salida.size() + leidos > maxBytes) {
        err = "el archivo de actualizaciones es demasiado grande";
        break;
      }
      salida.append(buf, leidos);
    }
    if (!err.empty()) break;
    ok = true;
  } while (false);
  if (pedido) WinHttpCloseHandle(pedido);
  if (conexion) WinHttpCloseHandle(conexion);
  WinHttpCloseHandle(sesion);
  return ok;
}

// Descarga el instalador a un archivo y calcula su sha256 mientras escribe.
bool httpsDescargar(const std::string& urlUtf8, const std::string& destinoUtf8, size_t maxBytes,
                    std::string& sha256Hex, size_t& bytes, std::string& err) {
  bytes = 0;
  sha256Hex.clear();
  Direccion d;
  if (!partirDireccion(utf8ToWide(urlUtf8), d, err)) return false;
  std::wstring destino = utf8ToWide(destinoUtf8);
  FILE* f = _wfopen(destino.c_str(), L"wb");
  if (!f) {
    err = "no se pudo crear el archivo del instalador";
    return false;
  }
  HINTERNET sesion = WinHttpOpen(L"OL Producciones correo", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                 WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!sesion) {
    fclose(f);
    err = "no se pudo iniciar la conexion de actualizaciones";
    return false;
  }
  WinHttpSetTimeouts(sesion, 5000, 10000, 30000, 60000);
  bool ok = false;
  HINTERNET conexion = nullptr;
  HINTERNET pedido = nullptr;
  Sha256 hash;
  do {
    conexion = WinHttpConnect(sesion, d.host.c_str(), d.puerto, 0);
    if (!conexion) {
      err = "no se pudo conectar con el servidor de actualizaciones";
      break;
    }
    pedido = WinHttpOpenRequest(conexion, L"GET", d.ruta.c_str(), nullptr, WINHTTP_NO_REFERER,
                                WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!pedido) {
      err = "no se pudo preparar la descarga del instalador";
      break;
    }
    DWORD politica = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(pedido, WINHTTP_OPTION_REDIRECT_POLICY, &politica, sizeof politica);
    if (!WinHttpSendRequest(pedido, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0,
                            0)) {
      err = "no se pudo pedir el instalador";
      break;
    }
    if (!WinHttpReceiveResponse(pedido, nullptr)) {
      err = "el servidor de actualizaciones no respondio";
      break;
    }
    DWORD codigo = 0;
    DWORD tam = sizeof codigo;
    WinHttpQueryHeaders(pedido, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &codigo, &tam, WINHTTP_NO_HEADER_INDEX);
    if (codigo != 200) {
      err = "el servidor del instalador respondio con codigo " + std::to_string((int)codigo);
      break;
    }
    bool cortado = false;
    while (true) {
      DWORD disponibles = 0;
      if (!WinHttpQueryDataAvailable(pedido, &disponibles)) {
        err = "se corto la descarga del instalador";
        cortado = true;
        break;
      }
      if (disponibles == 0) break;
      char buf[32768];
      DWORD leidos = 0;
      DWORD pedir = disponibles < sizeof buf ? disponibles : (DWORD)sizeof buf;
      if (!WinHttpReadData(pedido, buf, pedir, &leidos)) {
        err = "se corto la lectura del instalador";
        cortado = true;
        break;
      }
      if (leidos == 0) break;
      if (bytes + leidos > maxBytes) {
        err = "el instalador es mas grande de lo que dice el archivo de actualizaciones";
        cortado = true;
        break;
      }
      if (fwrite(buf, 1, leidos, f) != leidos) {
        err = "no se pudo escribir el instalador en el disco";
        cortado = true;
        break;
      }
      hash.update(buf, leidos);
      bytes += leidos;
    }
    if (cortado) break;
    ok = true;
  } while (false);
  if (pedido) WinHttpCloseHandle(pedido);
  if (conexion) WinHttpCloseHandle(conexion);
  WinHttpCloseHandle(sesion);
  if (f) fclose(f);
  if (!ok) {
    DeleteFileW(destino.c_str());
    return false;
  }
  sha256Hex = hash.hexDigest();
  return true;
}

std::wstring carpetaTemporalActualizacion() {
  wchar_t base[MAX_PATH];
  DWORD n = GetTempPathW(MAX_PATH, base);
  std::wstring dir = n ? std::wstring(base, n) : L".\\";
  if (!dir.empty() && dir.back() != L'\\') dir.push_back(L'\\');
  dir += L"OLProduccionesCorreo";
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir;
}

}  // namespace

std::string urlManifiesto() {
  wchar_t buf[1024];
  DWORD n = GetEnvironmentVariableW(L"CORREO_UPDATE_URL", buf, 1024);
  if (n > 0 && n < 1024) {
    std::string s = wideToUtf8(std::wstring(buf, n));
    if (urlIsHttps(s)) return s;
  }
  return std::string(kUrlManifiesto);
}

void registrarActualizacion(const std::string& texto) {
  std::string ruta = configDirectory() + "\\actualizaciones.log";
  FILE* f = fopen(ruta.c_str(), "ab");
  if (!f) return;
  fseek(f, 0, SEEK_END);
  long tam = ftell(f);
  fclose(f);
  if (tam > 200 * 1024) {
    f = fopen(ruta.c_str(), "wb");
    if (!f) return;
    fclose(f);
  }
  std::time_t ahora = std::time(nullptr);
  char fecha[64] = {0};
  struct tm tmv;
  localtime_s(&tmv, &ahora);
  strftime(fecha, sizeof fecha, "%Y-%m-%d %H:%M:%S", &tmv);
  f = fopen(ruta.c_str(), "ab");
  if (!f) return;
  fprintf(f, "%s  %s\n", fecha, texto.c_str());
  fclose(f);
}

UpdateCheck comprobarActualizacion(const std::string& versionActual, bool descargar) {
  UpdateCheck r;
  std::string err;
  const std::string base = urlManifiesto();
  if (!urlIsHttps(base)) {
    r.error = "la direccion de actualizaciones no es https";
    return r;
  }
  std::string manifiesto;
  if (!httpsGet(base, kMaxManifiesto, manifiesto, err)) {
    r.error = err;
    registrarActualizacion("sin comprobar: " + err);
    return r;
  }
  std::string firmaTexto;
  if (!httpsGet(base + ".sig", kMaxFirma, firmaTexto, err)) {
    r.error = err;
    registrarActualizacion("sin firma: " + err);
    return r;
  }
  std::string firma;
  if (!base64Decode(trim(firmaTexto), firma) || firma.empty()) {
    r.error = "la firma del archivo de actualizaciones no se pudo leer";
    registrarActualizacion(r.error);
    return r;
  }
  std::string clave;
  if (!base64Decode(kUpdatePublicKeyDerBase64, clave) || clave.empty()) {
    r.error = "no hay clave publica de actualizaciones";
    registrarActualizacion(r.error);
    return r;
  }
  if (!verificarFirmaRsaSha256(manifiesto, firma, clave, err)) {
    r.error = err;
    registrarActualizacion("firma rechazada: " + err);
    return r;
  }
  UpdateManifest m;
  if (!parseUpdateManifest(manifiesto, m, err)) {
    r.error = err;
    registrarActualizacion("manifiesto rechazado: " + err);
    return r;
  }
  if (urlHost(m.url) != urlHost(base)) {
    r.error = "el instalador no esta en el mismo servidor que el archivo de actualizaciones";
    registrarActualizacion(r.error);
    return r;
  }
  r.ok = true;
  if (compareVersions(m.version, versionActual) <= 0) {
    registrarActualizacion("al dia: " + versionActual);
    return r;
  }
  r.hayNueva = true;
  r.version = m.version;
  r.notas = m.notas;
  if (!descargar) return r;

  std::wstring destino = carpetaTemporalActualizacion() + L"\\OLProduccionesCorreo-Setup-" +
                         utf8ToWide(m.version) + L".exe";
  std::string destinoUtf8 = wideToUtf8(destino);
  std::string sha;
  size_t bytes = 0;
  if (!httpsDescargar(m.url, destinoUtf8, (size_t)m.size, sha, bytes, err)) {
    r.error = err;
    registrarActualizacion("descarga rechazada: " + err);
    return r;
  }
  if (bytes != (size_t)m.size || sha != m.sha256) {
    DeleteFileW(destino.c_str());
    r.error = "el instalador descargado no coincide con el sha256 publicado";
    registrarActualizacion(r.error);
    return r;
  }
  r.descargada = true;
  r.rutaInstalador = destinoUtf8;
  registrarActualizacion("descargada " + m.version + " (" + std::to_string((long long)bytes) +
                         " bytes, sha256 " + sha + ")");
  return r;
}

bool ejecutarInstalador(const std::string& rutaUtf8, std::string& error) {
  std::wstring ruta = utf8ToWide(rutaUtf8);
  std::wstring linea = L"\"" + ruta + L"\" /SILENT /CLOSEAPPLICATIONS /NORESTART";
  STARTUPINFOW si;
  ZeroMemory(&si, sizeof si);
  si.cb = sizeof si;
  PROCESS_INFORMATION pi;
  ZeroMemory(&pi, sizeof pi);
  std::vector<wchar_t> cmd(linea.begin(), linea.end());
  cmd.push_back(L'\0');
  if (!CreateProcessW(ruta.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si,
                      &pi)) {
    error = "no se pudo abrir el instalador";
    registrarActualizacion(error);
    return false;
  }
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  registrarActualizacion("instalador lanzado: " + rutaUtf8);
  return true;
}

}  // namespace correo
