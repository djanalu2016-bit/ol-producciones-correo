// Entrada con la cuenta de Google desde el programa.
// Abre el navegador, espera la respuesta en una direccion local del propio
// programa y cambia el codigo por un permiso de larga duracion.
#pragma once
#include <windows.h>

#include <string>

#include "oauth.h"

namespace correo {

// Flujo completo: abre el navegador, espera a que Google devuelva el codigo en
// 127.0.0.1, lo canjea y deja el permiso en out. owner puede ser nullptr.
bool oauthSignIn(HWND owner, const std::string& clientId, const std::string& clientSecret,
                 OAuthTokens& out, std::string& err);

// Pide un permiso nuevo de corta duracion usando el de larga duracion.
bool oauthRefresh(const std::string& clientId, const std::string& clientSecret,
                  const std::string& refreshToken, OAuthTokens& out, std::string& err);

}  // namespace correo
