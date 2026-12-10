// Pruebas del actualizador que no necesitan Windows: hash, versiones y
// lectura del archivo de actualizaciones.
#include <cstdio>
#include <string>

#include "manifest.h"
#include "sha256.h"
#include "test_framework.h"
#include "util.h"

using namespace correo;

TEST(sha256_vectores_conocidos) {
  CHECK_STR(sha256Hex(""),
            "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  CHECK_STR(sha256Hex("abc"),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  std::string largo(1000000, 'a');
  CHECK_STR(sha256Hex(largo),
            "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
  // En dos pedazos debe dar lo mismo que de una vez.
  Sha256 s;
  s.update("ab", 2);
  s.update("c", 1);
  CHECK_STR(s.hexDigest(), sha256Hex("abc"));
}

TEST(sha256_archivo) {
  std::string ruta = "prueba-sha256.bin";
  FILE* f = fopen(ruta.c_str(), "wb");
  CHECK(f != nullptr);
  if (!f) return;
  fwrite("abc", 1, 3, f);
  fclose(f);
  std::string hex, err;
  CHECK(sha256FileHex(ruta, hex, err));
  CHECK_STR(hex, sha256Hex("abc"));
  remove(ruta.c_str());
  CHECK(!sha256FileHex("no-existe-jamas.bin", hex, err));
}

TEST(comparar_versiones) {
  CHECK(compareVersions("1.1.0", "1.0.0") > 0);
  CHECK(compareVersions("1.0.0", "1.1.0") < 0);
  CHECK(compareVersions("1.0.0", "1.0.0") == 0);
  CHECK(compareVersions("1.0", "1.0.0") == 0);
  CHECK(compareVersions("1.10.0", "1.9.9") > 0);
  CHECK(compareVersions("2.0.0", "1.99.99") > 0);
  CHECK(compareVersions("1.0.0.1", "1.0.0") > 0);
}

TEST(direcciones_https) {
  CHECK(urlIsHttps("https://olproducciones.com/correo/actualizaciones.json"));
  CHECK(!urlIsHttps("http://olproducciones.com/correo/actualizaciones.json"));
  CHECK(!urlIsHttps("ftp://olproducciones.com/x"));
  CHECK(!urlIsHttps(""));
  CHECK_STR(urlHost("https://GitHub.com/a/b.json"), "github.com");
  CHECK_STR(urlHost("https://github.com:443/a"), "github.com");
  CHECK_STR(urlHost("https://usuario:clave@github.com/a"), "github.com");
  CHECK_STR(urlHost("http://github.com/a"), "");
}

TEST(manifiesto_valido) {
  std::string json =
      "{\"version\":\"1.2.0\",\"url\":\"https://olproducciones.com/correo/"
      "OLProduccionesCorreo-Setup-1.2.0.exe\",\"sha256\":\"" +
      sha256Hex("instalador de prueba") +
      "\",\"size\":21,\"notas\":\"Arreglos de accesibilidad\"}";
  UpdateManifest m;
  std::string err;
  CHECK(parseUpdateManifest(json, m, err));
  CHECK_STR(m.version, "1.2.0");
  CHECK_INT(m.size, 21);
  CHECK_STR(m.notas, "Arreglos de accesibilidad");
  CHECK(m.url.find("OLProduccionesCorreo-Setup-1.2.0.exe") != std::string::npos);
}

TEST(manifiesto_rechazos) {
  UpdateManifest m;
  std::string err;
  const std::string sha = sha256Hex("x");

  CHECK(!parseUpdateManifest("", m, err));
  CHECK(!parseUpdateManifest("no es json", m, err));
  CHECK(!parseUpdateManifest("[1,2,3]", m, err));
  // Falta el tamano.
  CHECK(!parseUpdateManifest("{\"version\":\"1.2.0\",\"url\":\"https://a.com/x.exe\",\"sha256\":\"" +
                                 sha + "\"}",
                             m, err));
  // Falta la version.
  CHECK(!parseUpdateManifest("{\"url\":\"https://a.com/x.exe\",\"sha256\":\"" + sha +
                                 "\",\"size\":10}",
                             m, err));
  // Direccion sin https.
  CHECK(!parseUpdateManifest("{\"version\":\"1.2.0\",\"url\":\"http://a.com/x.exe\",\"sha256\":\"" +
                                 sha + "\",\"size\":10}",
                             m, err));
  // Hash con forma equivocada.
  CHECK(!parseUpdateManifest(
      "{\"version\":\"1.2.0\",\"url\":\"https://a.com/x.exe\",\"sha256\":\"123\",\"size\":10}", m,
      err));
  // Version con letras.
  CHECK(!parseUpdateManifest("{\"version\":\"1.2beta\",\"url\":\"https://a.com/x.exe\",\"sha256\":\"" +
                                 sha + "\",\"size\":10}",
                             m, err));
  // Tamano absurdo.
  CHECK(!parseUpdateManifest("{\"version\":\"1.2.0\",\"url\":\"https://a.com/x.exe\",\"sha256\":\"" +
                                 sha + "\",\"size\":999999999999}",
                             m, err));
  // Sobra contenido despues del objeto.
  CHECK(!parseUpdateManifest("{\"version\":\"1.2.0\",\"url\":\"https://a.com/x.exe\",\"sha256\":\"" +
                                 sha + "\",\"size\":10} sobra",
                             m, err));
}

TEST(manifiesto_ignora_campos_nuevos) {
  std::string json =
      "{\"version\":\"1.3.0\",\"url\":\"https://a.com/x.exe\",\"sha256\":\"" + sha256Hex("x") +
      "\",\"size\":10,\"campo_del_futuro\":\"lo que sea\"}";
  UpdateManifest m;
  std::string err;
  CHECK(parseUpdateManifest(json, m, err));
  CHECK_STR(m.version, "1.3.0");
}

TEST(manifiesto_con_acentos) {
  std::string json = "{\"version\":\"1.4.0\",\"url\":\"https://a.com/x.exe\",\"sha256\":\"" +
                     sha256Hex("x") + "\",\"size\":10,\"notas\":\"Correcci\\u00f3n de acentos\"}";
  UpdateManifest m;
  std::string err;
  CHECK(parseUpdateManifest(json, m, err));
  CHECK_STR(m.notas, "Correcci\xC3\xB3n de acentos");
}
