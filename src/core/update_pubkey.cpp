#include "update_pubkey.h"

namespace correo {

// Clave publica RSA-3072 en formato DER (SubjectPublicKeyInfo), base64.
// Se cambio en la 1.1.3 porque la clave anterior se perdio; desde esta
// version la actualizacion automatica vuelve a funcionar.
const char* const kUpdatePublicKeyDerBase64 =
    "MIIBojANBgkqhkiG9w0BAQEFAAOCAY8AMIIBigKCAYEAvVCFqULNq13bBYWUTbnII6Y6d/Q0X/CW"
    "rvCbnCsZ7rXLmmSrwI6kbfC1gSUw1DU0G7qtWW8FSueFyKD+JBSoYaknPiCbnOMKsYGBBK+bDYoj"
    "dOU2T53sq+u0N6gx0YJNiZGQ3VOLNHk3SsqIP/7yu7RxxSQSwxnE13/FQTqGnlNx7XmmXdvjc7hM"
    "lDK7KJIeGT+MMMGS9ky41G55/Le6XdzMWmMmL6mACF8Ix9o1HDlvrpJgnJrvNEUJJvvGmCVfEEHP"
    "lfxA/t/vgkIpUR9ZqWdi1xDugaKBiYxnX/UuEn8+QuH3g0FGucY1QQv28/1jI9pmwFW47QI1bU/b"
    "pqgpnCUXpbt7NtxV2KqrMhJvXLBmgdsD5c1TTXHH5alqKCERhY2zwD/E1aTRK6OXynf+QDO2AO+u"
    "z/nVdxtUZM84HOON1Zvw6UcqDPJBi7YPPotwEf2U+ssZ3b/UCMDBC8ez0zkZH12gxc6SJgv6X68/"
    "zPh+55hPmSK8OC40Y4hEomG3AgMBAAE=";

}  // namespace correo
