// Pruebas de la comprobacion de firma del archivo de actualizaciones.
// Son portables: corren igual en Windows y en Linux, asi que la firma se
// comprueba aqui antes de llegar a ninguna maquina con Windows.
#include <string>

#include "rsa_verify.h"
#include "test_framework.h"
#include "update_pubkey.h"
#include "util.h"

using namespace correo;

namespace {

// Clave publica de pruebas (RSA-2048). La privada no esta en el repositorio.
const char* const kClavePruebas =
    "MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAuSjWH/t8wkJTT8+ML+R3daZ4het8xa5Nqb58uP3pW8+94+GHHAPCSWpWax/HfaS7GrwufiK6mO7MwDSuWh6dpmG6ROAKFVYdh2OqvDzEdKpb2PZ2yQ3/YL37PuoGkW48aPc84MalEYBYwmFKNLmzTtZGXeV3AKe9DUrCVhr2bq/6LnKlC209NB/D8IXFZ8Ai+eTpg7Yr9sR43wiJKMkrBT3YbQcK2GgH8WqsBCsfYHoawFdLibFlaujw07iZB+o7mXp6Ej4PGfzwsY7OSyZDR3w7+1K1oCwJAn/UNuhrp/6DQLRoALeFMgzkOfDIKn/WK+2cLfwoC7EZdHMpy2SeqQIDAQAB";

// Manifiesto firmado con la clave de pruebas, tal cual se firmo (con su salto
// de linea final). Si cambia un solo byte, la firma deja de valer.
const char* const kManifiestoFirmado =
    "{\"version\":\"1.1.0\",\"url\":\"https://olproducciones.com/correo/OLProduccionesCorreo-Setup-1.1.0.exe\",\"sha256\":\"0000000000000000000000000000000000000000000000000000000000000000\",\"size\":123456,\"notas\":\"Prueba de firma\"}\n";

const char* const kFirma =
    "N4jvsfebHGicud21rx7RMvX+LwZt1MQJZwt0+3N2KttgNYvFObUyQWmYkHyjcUAVUJhAMWG2GItaFLdU9X6MCA+IUWpW5bVUAwSJ1EIAbYUcoWuh4GWHhw8Kek8U3sLlJtSDBAGYalS2NmGQ6IRp5EAdPQ3i2LVetoO3+vNMhq3qjczzVzh9K9rX03S13AClYttxiW9HHe6DxRIVwRTtU02fhH9b5XV8rmwxLq9wCXL7o/EuFTNfqLH3Lcqs3ctf9OnnJemjL4FCHAIsDtdL/eSd+gGD9mVQyrjzXN0JySIE6kKtxrR9hIHr2ZD/ithIQZSPhHYpfRe4snu23HSOSQ==";

std::string decodificar(const char* b64) {
  std::string out;
  base64Decode(b64, out);
  return out;
}

}  // namespace

TEST(firma_valida) {
  std::string error;
  CHECK(verificarFirmaRsaSha256(kManifiestoFirmado, decodificar(kFirma),
                                decodificar(kClavePruebas), error));
  CHECK_STR(error, "");
}

TEST(firma_rechaza_manifiesto_cambiado) {
  std::string manipulado = kManifiestoFirmado;
  size_t pos = manipulado.find("1.1.0");
  CHECK(pos != std::string::npos);
  if (pos != std::string::npos) manipulado[pos] = '9';
  std::string error;
  CHECK(!verificarFirmaRsaSha256(manipulado, decodificar(kFirma), decodificar(kClavePruebas),
                                 error));
  CHECK(!error.empty());
}

TEST(firma_rechaza_cambio_de_un_solo_byte_al_final) {
  std::string manipulado = kManifiestoFirmado;
  manipulado.push_back(' ');
  std::string error;
  CHECK(!verificarFirmaRsaSha256(manipulado, decodificar(kFirma), decodificar(kClavePruebas),
                                 error));
}

TEST(firma_rechaza_otra_clave) {
  std::string error;
  // Firmado con la clave de pruebas y comprobado con la clave publicada: no vale.
  CHECK(!verificarFirmaRsaSha256(kManifiestoFirmado, decodificar(kFirma),
                                 decodificar(kUpdatePublicKeyDerBase64), error));
  CHECK(!error.empty());
}

TEST(firma_rechaza_firma_invalida) {
  std::string error;
  CHECK(!verificarFirmaRsaSha256(kManifiestoFirmado, std::string(), decodificar(kClavePruebas),
                                 error));
  CHECK(!verificarFirmaRsaSha256(kManifiestoFirmado, std::string(256, 'x'),
                                 decodificar(kClavePruebas), error));
  std::string firma = decodificar(kFirma);
  firma[10] = (char)(firma[10] ^ 0x01);
  CHECK(!verificarFirmaRsaSha256(kManifiestoFirmado, firma, decodificar(kClavePruebas), error));
}

TEST(firma_rechaza_clave_rota) {
  std::string error;
  CHECK(!verificarFirmaRsaSha256(kManifiestoFirmado, decodificar(kFirma), std::string(), error));
  CHECK(!verificarFirmaRsaSha256(kManifiestoFirmado, decodificar(kFirma), "no es DER", error));
}
