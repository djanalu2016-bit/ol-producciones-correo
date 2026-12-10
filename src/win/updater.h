// Actualizacion automatica: comprobacion, descarga verificada y arranque del
// instalador. Nada se ejecuta si la firma o el sha256 no cuadran.
#pragma once
#include <string>

namespace correo {

struct UpdateCheck {
  bool ok = false;           // la comprobacion termino sin error
  bool hayNueva = false;     // el canal ofrece una version mas nueva
  bool descargada = false;   // el instalador esta en disco y verificado
  std::string version;       // version ofrecida por el canal
  std::string notas;         // texto corto del canal
  std::string rutaInstalador;  // UTF-8; solo si descargada
  std::string error;         // motivo en espanol, para el registro
};

// Direccion del archivo de actualizaciones (se puede cambiar con la variable
// de entorno CORREO_UPDATE_URL, solo para pruebas).
std::string urlManifiesto();

UpdateCheck comprobarActualizacion(const std::string& versionActual, bool descargar);

// Lanza el instalador en silencio y sin reiniciar. Despues hay que cerrar el
// programa para que el instalador pueda reemplazar el ejecutable.
bool ejecutarInstalador(const std::string& ruta, std::string& error);

void registrarActualizacion(const std::string& texto);

}  // namespace correo
