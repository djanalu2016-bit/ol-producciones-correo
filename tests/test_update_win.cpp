// Pruebas que solo corren en Windows: conservacion de la configuracion al
// instalar encima y comprobacion del canal publicado de verdad.
//
// Ninguna prueba usa datos reales de correo: las cuentas del archivo de
// ejemplo son inventadas.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "account.h"
#include "sha256.h"
#include "test_framework.h"
#include "updater.h"
#include "util.h"

using namespace correo;

TEST(configuracion_de_la_100_se_conserva) {
  // Archivo tal como lo dejaba la version 1.0.0: sin autoUpdate ni lastUpdateCheck.
  const char* ruta = "prueba-cuentas-100.ini";
  FILE* f = fopen(ruta, "wb");
  CHECK(f != nullptr);
  if (!f) return;
  const char* contenido =
      "[general]\n"
      "downloadDir=C:\\\\Users\\\\Ana\\\\Descargas\n"
      "\n"
      "[cuenta]\n"
      "id=c1\n"
      "name=Contacto\n"
      "email=ejemplo1@dominio-de-prueba.test\n"
      "imapHost=mail.dominio-de-prueba.test\n"
      "imapPort=993\n"
      "imapTls=1\n"
      "smtpHost=mail.dominio-de-prueba.test\n"
      "smtpPort=465\n"
      "smtpTls=1\n"
      "smtpStartTls=0\n"
      "user=ejemplo1@dominio-de-prueba.test\n"
      "pass=clave-de-prueba-1\n"
      "sentFolder=Sent\n"
      "draftsFolder=Drafts\n"
      "trashFolder=Trash\n"
      "\n"
      "[cuenta]\n"
      "id=c2\n"
      "name=Programas\n"
      "email=ejemplo2@dominio-de-prueba.test\n"
      "imapHost=mail.dominio-de-prueba.test\n"
      "imapPort=993\n"
      "imapTls=1\n"
      "smtpHost=mail.dominio-de-prueba.test\n"
      "smtpPort=465\n"
      "smtpTls=1\n"
      "user=ejemplo2@dominio-de-prueba.test\n"
      "pass=clave-de-prueba-2\n";
  fwrite(contenido, 1, strlen(contenido), f);
  fclose(f);

  AppConfig cfg;
  std::string err;
  CHECK(loadConfigFrom(ruta, cfg, err));
  CHECK_INT((long)cfg.accounts.size(), 2);
  if (cfg.accounts.size() == 2) {
    CHECK_STR(cfg.accounts[0].email, "ejemplo1@dominio-de-prueba.test");
    CHECK_STR(cfg.accounts[0].password, "clave-de-prueba-1");
    CHECK_INT(cfg.accounts[0].imapPort, 993);
    CHECK_STR(cfg.accounts[1].email, "ejemplo2@dominio-de-prueba.test");
    CHECK_STR(cfg.accounts[1].password, "clave-de-prueba-2");
    CHECK_STR(cfg.accounts[1].sentFolder, "Sent");
  }
  // Los campos nuevos toman su valor por defecto, sin perder nada.
  CHECK_INT(cfg.autoUpdate, 1);
  CHECK_INT((long)cfg.lastUpdateCheck, 0);

  // Se guarda con la version nueva y se vuelve a leer: todo sigue igual.
  cfg.autoUpdate = 2;
  cfg.lastUpdateCheck = 1765000000;
  CHECK(saveConfigTo(ruta, cfg, err));
  AppConfig otra;
  CHECK(loadConfigFrom(ruta, otra, err));
  CHECK_INT((long)otra.accounts.size(), 2);
  CHECK_INT(otra.autoUpdate, 2);
  CHECK_INT((long)otra.lastUpdateCheck, 1765000000);
  if (otra.accounts.size() == 2) {
    CHECK_STR(otra.accounts[0].password, "clave-de-prueba-1");
    CHECK_STR(otra.accounts[1].email, "ejemplo2@dominio-de-prueba.test");
  }
  remove(ruta);
}

TEST(canal_en_vivo) {
  const char* activo = getenv("CORREO_LIVE_UPDATE");
  if (!activo || std::string(activo) != "1") {
    printf("   (se salta: CORREO_LIVE_UPDATE no esta en 1)\n");
    return;
  }
  // Con una version imposible de superar, el canal debe contestar sin novedad.
  UpdateCheck alto = comprobarActualizacion("99.0.0", false);
  CHECK(alto.ok);
  CHECK(!alto.hayNueva);

  // Con la version entregada, el canal debe ofrecer una nueva, descargarla y
  // verificar su sha256 contra la firma publicada.
  UpdateCheck r = comprobarActualizacion("1.0.0", true);
  if (!r.ok) printf("   error del canal: %s\n", r.error.c_str());
  CHECK(r.ok);
  CHECK(r.hayNueva);
  CHECK(r.descargada);
  CHECK(!r.version.empty());
  CHECK(!r.rutaInstalador.empty());
  if (r.descargada) {
    std::string hex, err;
    CHECK(sha256FileHex(r.rutaInstalador, hex, err));
    CHECK_INT((long)hex.size(), 64);
    remove(r.rutaInstalador.c_str());
  }
}
