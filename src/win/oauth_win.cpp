// Entrada con la cuenta de Google: navegador, respuesta local y canje del codigo.
#include "oauth_win.h"

#include <shellapi.h>
#include <windows.h>
#include <winhttp.h>

#include <string>

#include "net.h"
#include "oauth.h"
#include "util.h"

namespace correo {
namespace {

const wchar_t* kServidor = L"oauth2.googleapis.com";
const wchar_t* kRuta = L"/token";

// POST de formulario contra el servidor de Google. Devuelve el cuerpo tal cual.
bool postForm(const std::string& cuerpo, std::string& salida, std::string& err) {
  salida.clear();
  HINTERNET sesion = WinHttpOpen(L"Ol Producciones correo", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                 WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!sesion) {
    err = "No se pudo abrir la conexion con Google.";
    return false;
  }
  WinHttpSetTimeouts(sesion, 5000, 5000, 15000, 30000);
  bool ok = false;
  HINTERNET conexion = nullptr;
  HINTERNET pedido = nullptr;
  do {
    conexion = WinHttpConnect(sesion, kServidor, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!conexion) {
      err = "No se pudo conectar con Google.";
      break;
    }
    pedido = WinHttpOpenRequest(conexion, L"POST", kRuta, nullptr, WINHTTP_NO_REFERER,
                                WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!pedido) {
      err = "No se pudo preparar el pedido a Google.";
      break;
    }
    const wchar_t* tipo = L"Content-Type: application/x-www-form-urlencoded\r\n";
    if (!WinHttpSendRequest(pedido, tipo, (DWORD)-1L, (LPVOID)cuerpo.data(),
                            (DWORD)cuerpo.size(), (DWORD)cuerpo.size(), 0)) {
      err = "No se pudo enviar el pedido a Google.";
      break;
    }
    if (!WinHttpReceiveResponse(pedido, nullptr)) {
      err = "Google no respondio.";
      break;
    }
    while (true) {
      DWORD disponibles = 0;
      if (!WinHttpQueryDataAvailable(pedido, &disponibles)) {
        err = "Se corto la respuesta de Google.";
        break;
      }
      if (disponibles == 0) {
        ok = true;
        break;
      }
      char buf[4096];
      DWORD leidos = 0;
      DWORD pedir = disponibles < sizeof buf ? disponibles : (DWORD)sizeof buf;
      if (!WinHttpReadData(pedido, buf, pedir, &leidos)) {
        err = "Se corto la lectura de la respuesta de Google.";
        break;
      }
      salida.append(buf, leidos);
      if (salida.size() > 64 * 1024) break;
    }
  } while (false);
  if (pedido) WinHttpCloseHandle(pedido);
  if (conexion) WinHttpCloseHandle(conexion);
  WinHttpCloseHandle(sesion);
  return ok;
}

// Contesta al navegador para que la persona vea algo claro y pueda cerrar.
void responderNavegador(Socket& s, const char* mensaje) {
  std::string texto = mensaje;
  std::string cuerpo =
      "<!doctype html><meta charset=\"utf-8\"><title>Ol Producciones</title>"
      "<body style=\"font-family:Segoe UI,Arial,sans-serif;margin:3em\"><h2>" +
      texto + "</h2></body>";
  std::string resp = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: ";
  resp += std::to_string(cuerpo.size());
  resp += "\r\nConnection: close\r\n\r\n";
  resp += cuerpo;
  std::string e;
  s.writeAll(resp.data(), resp.size(), e);
  s.close();
}

// Espera la linea "GET /?codigo... HTTP/1.1" del navegador.
bool esperarCodigo(Socket& s, std::string& consulta, std::string& err) {
  std::string datos;
  char buf[1024];
  while (datos.size() < 8192) {
    int n = s.readSome(buf, sizeof buf);
    if (n <= 0) {
      err = "El navegador no devolvio la respuesta de Google.";
      return false;
    }
    datos.append(buf, (size_t)n);
    size_t fin = datos.find("\r\n");
    if (fin != std::string::npos) break;
  }
  size_t espacio = datos.find(' ');
  if (espacio == std::string::npos) {
    err = "La respuesta del navegador no se entendio.";
    return false;
  }
  size_t inicio = datos.find('/', espacio);
  size_t fin = datos.find(' ', inicio);
  if (inicio == std::string::npos || fin == std::string::npos) {
    err = "La respuesta del navegador no se entendio.";
    return false;
  }
  consulta = datos.substr(inicio + 1, fin - inicio - 1);
  size_t pregunta = consulta.find('?');
  if (pregunta != std::string::npos) consulta = consulta.substr(pregunta + 1);
  return true;
}

}  // namespace

bool oauthSignIn(HWND owner, const std::string& clientId, const std::string& clientSecret,
                 OAuthTokens& out, std::string& err) {
  TcpListener listener;
  int puerto = 0;
  if (!listener.listenOn(0, puerto, err) || puerto <= 0) {
    err = "No se pudo abrir la direccion local para recibir la respuesta de Google.";
    return false;
  }
  std::string redirectUri = "http://127.0.0.1:" + std::to_string(puerto) + "/";
  std::string verifier = oauthPkceVerifier();
  std::string challenge = oauthPkceChallenge(verifier);
  std::string state = oauthRandomHex(16);
  std::string url = oauthAuthUrl(clientId, redirectUri, challenge, state);

  std::wstring wurl = utf8ToWide(url);
  HINSTANCE r = ShellExecuteW(owner, L"open", wurl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
  if ((INT_PTR)r <= 32) {
    err = "No se pudo abrir el navegador para entrar con Google.";
    return false;
  }

  Socket s = listener.acceptOne(300000);
  if (!s.valid()) {
    err = "No llego la respuesta de Google. Se puede volver a intentar.";
    return false;
  }
  std::string consulta;
  if (!esperarCodigo(s, consulta, err)) {
    responderNavegador(s, "No se pudo completar la entrada. Se puede cerrar esta ventana.");
    return false;
  }
  std::string code, devuelto, error;
  oauthParseRedirect(consulta, code, devuelto, error);
  if (!error.empty()) {
    responderNavegador(s, "Google no autorizo la entrada. Se puede cerrar esta ventana.");
    err = "Google no autorizo la entrada: " + error;
    return false;
  }
  if (code.empty() || devuelto != state) {
    responderNavegador(s, "No se pudo completar la entrada. Se puede cerrar esta ventana.");
    err = "La respuesta de Google no coincidio con la que se esperaba.";
    return false;
  }
  responderNavegador(s, "Listo. Ya puede cerrar esta ventana y volver al programa.");

  std::string cuerpo = oauthExchangeBody(clientId, clientSecret, code, redirectUri, verifier);
  std::string respuesta;
  if (!postForm(cuerpo, respuesta, err)) return false;
  std::string detalle;
  if (!oauthParseTokens(respuesta, out, detalle)) {
    err = "Google no devolvio el permiso. " + detalle;
    return false;
  }
  return true;
}

bool oauthRefresh(const std::string& clientId, const std::string& clientSecret,
                  const std::string& refreshToken, OAuthTokens& out, std::string& err) {
  if (refreshToken.empty()) {
    err = "No hay un permiso guardado de Google para esta cuenta.";
    return false;
  }
  std::string cuerpo = oauthRefreshBody(clientId, clientSecret, refreshToken);
  std::string respuesta;
  if (!postForm(cuerpo, respuesta, err)) return false;
  std::string detalle;
  if (!oauthParseTokens(respuesta, out, detalle)) {
    err = "El permiso de Google vencio. Hay que volver a entrar con Google.";
    return false;
  }
  if (out.refreshToken.empty()) out.refreshToken = refreshToken;
  return true;
}

}  // namespace correo
