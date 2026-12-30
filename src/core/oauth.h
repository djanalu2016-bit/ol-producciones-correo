// Entrada con la cuenta de Google (OAuth 2.0 para aplicaciones de escritorio).
// El programa abre el navegador, recibe el codigo en una direccion local y
// cambia ese codigo por un permiso de larga duracion. Con ese permiso entra por
// IMAP y SMTP sin pedir contrasena.
#pragma once
#include <cstdint>
#include <string>

namespace correo {

struct OAuthTokens {
  std::string accessToken;
  std::string refreshToken;
  std::string tokenType;
  std::string scope;
  long long expiresAt = 0;  // segundos desde 1970
};

// Verificador y desafio PKCE (metodo S256).
std::string oauthPkceVerifier();
std::string oauthPkceChallenge(const std::string& verifier);
std::string oauthRandomHex(size_t bytes);

// Direccion que se abre en el navegador.
std::string oauthAuthUrl(const std::string& clientId, const std::string& redirectUri,
                         const std::string& challenge, const std::string& state);

// Lee "code", "state" o "error" de lo que devuelve el navegador.
bool oauthParseRedirect(const std::string& query, std::string& code, std::string& state,
                        std::string& error);

// Cuerpos de los dos POST contra el servidor de Google.
std::string oauthExchangeBody(const std::string& clientId, const std::string& clientSecret,
                              const std::string& code, const std::string& redirectUri,
                              const std::string& verifier);
std::string oauthRefreshBody(const std::string& clientId, const std::string& clientSecret,
                             const std::string& refreshToken);

// Lee la respuesta del servidor de Google.
bool oauthParseTokens(const std::string& json, OAuthTokens& out, std::string& err);

// Cadena de autenticacion para IMAP y SMTP (XOAUTH2), ya en base64.
std::string oauthXoauth2(const std::string& user, const std::string& accessToken);

}  // namespace correo
