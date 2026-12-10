#include "rsa_verify.h"

#include <cstdint>
#include <cstdio>
#include <vector>

#include "sha256.h"

namespace correo {
namespace {

// Numeros grandes en base 2^32, el menos significativo primero.
using Num = std::vector<uint32_t>;

void quitarCeros(Num& a) {
  while (!a.empty() && a.back() == 0) a.pop_back();
}

int comparar(const Num& a, const Num& b) {
  if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
  for (size_t i = a.size(); i-- > 0;) {
    if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
  }
  return 0;
}

Num restar(const Num& a, const Num& b) {  // exige a >= b
  Num r(a.size());
  int64_t acarreo = 0;
  for (size_t i = 0; i < a.size(); i++) {
    int64_t v = (int64_t)a[i] - (i < b.size() ? (int64_t)b[i] : 0) - acarreo;
    acarreo = v < 0 ? 1 : 0;
    if (v < 0) v += ((int64_t)1 << 32);
    r[i] = (uint32_t)v;
  }
  quitarCeros(r);
  return r;
}

Num multiplicar(const Num& a, const Num& b) {
  if (a.empty() || b.empty()) return Num();
  Num r(a.size() + b.size(), 0);
  for (size_t i = 0; i < a.size(); i++) {
    uint64_t acarreo = 0;
    for (size_t j = 0; j < b.size(); j++) {
      uint64_t cur = (uint64_t)a[i] * b[j] + r[i + j] + acarreo;
      r[i + j] = (uint32_t)(cur & 0xFFFFFFFFu);
      acarreo = cur >> 32;
    }
    size_t k = i + b.size();
    while (acarreo) {
      uint64_t cur = (uint64_t)r[k] + acarreo;
      r[k] = (uint32_t)(cur & 0xFFFFFFFFu);
      acarreo = cur >> 32;
      k++;
    }
  }
  quitarCeros(r);
  return r;
}

void desplazarIzquierda(Num& a) {
  uint32_t acarreo = 0;
  for (size_t i = 0; i < a.size(); i++) {
    uint32_t nuevo = a[i] >> 31;
    a[i] = (a[i] << 1) | acarreo;
    acarreo = nuevo;
  }
  if (acarreo) a.push_back(acarreo);
}

int bits(const Num& a) {
  if (a.empty()) return 0;
  int n = (int)(a.size() - 1) * 32;
  uint32_t alto = a.back();
  while (alto) {
    n++;
    alto >>= 1;
  }
  return n;
}

bool bitEn(const Num& a, int i) {
  size_t pos = (size_t)(i / 32);
  if (pos >= a.size()) return false;
  return ((a[pos] >> (i % 32)) & 1u) != 0;
}

// Resto por division larga binaria: simple y sin casos raros.
Num resto(const Num& a, const Num& m) {
  Num r;
  int n = bits(a);
  for (int i = n - 1; i >= 0; i--) {
    desplazarIzquierda(r);
    if (r.empty()) r.push_back(0);
    if (bitEn(a, i)) r[0] |= 1u;
    if (comparar(r, m) >= 0) r = restar(r, m);
  }
  quitarCeros(r);
  return r;
}

Num potenciaModular(const Num& base, const Num& exponente, const Num& modulo) {
  Num r;
  r.push_back(1u);
  int n = bits(exponente);
  for (int i = n - 1; i >= 0; i--) {
    r = resto(multiplicar(r, r), modulo);
    if (bitEn(exponente, i)) r = resto(multiplicar(r, base), modulo);
  }
  return r;
}

// Lee un TLV DER basico. Devuelve la posicion del contenido y su tamano.
struct Tlv {
  unsigned char etiqueta = 0;
  size_t inicio = 0;
  size_t largo = 0;
};

bool leerTlv(const std::string& d, size_t pos, Tlv& t, size_t& siguiente) {
  if (pos + 2 > d.size()) return false;
  t.etiqueta = (unsigned char)d[pos];
  size_t p = pos + 1;
  size_t largo = (unsigned char)d[p++];
  if (largo & 0x80) {
    size_t bytes = largo & 0x7f;
    if (bytes == 0 || bytes > 4 || p + bytes > d.size()) return false;
    largo = 0;
    for (size_t i = 0; i < bytes; i++) largo = (largo << 8) | (unsigned char)d[p++];
  }
  if (p + largo > d.size()) return false;
  t.inicio = p;
  t.largo = largo;
  siguiente = p + largo;
  return true;
}

// Saca modulo y exponente de una clave publica DER (SubjectPublicKeyInfo).
bool leerClavePublica(const std::string& der, Num& modulo, Num& exponente, std::string& error) {
  Tlv secuencia;
  size_t fin = 0;
  if (!leerTlv(der, 0, secuencia, fin) || secuencia.etiqueta != 0x30) {
    error = "la clave publica no es una secuencia DER";
    return false;
  }
  Tlv algoritmo;
  size_t trasAlgoritmo = 0;
  if (!leerTlv(der, secuencia.inicio, algoritmo, trasAlgoritmo) || algoritmo.etiqueta != 0x30) {
    error = "la clave publica no trae el algoritmo";
    return false;
  }
  Tlv bits;
  size_t finBits = 0;
  if (!leerTlv(der, trasAlgoritmo, bits, finBits) || bits.etiqueta != 0x03 || bits.largo < 2) {
    error = "la clave publica no trae los bits de la clave";
    return false;
  }
  std::string interno = der.substr(bits.inicio + 1, bits.largo - 1);
  Tlv rsa;
  size_t finRsa = 0;
  if (!leerTlv(interno, 0, rsa, finRsa) || rsa.etiqueta != 0x30) {
    error = "la clave publica no es una clave RSA";
    return false;
  }
  Tlv mod;
  size_t trasMod = 0;
  if (!leerTlv(interno, rsa.inicio, mod, trasMod) || mod.etiqueta != 0x02) {
    error = "la clave publica no trae el modulo";
    return false;
  }
  Tlv exp;
  size_t finExp = 0;
  if (!leerTlv(interno, trasMod, exp, finExp) || exp.etiqueta != 0x02) {
    error = "la clave publica no trae el exponente";
    return false;
  }
  std::string n = interno.substr(mod.inicio, mod.largo);
  while (n.size() > 1 && (unsigned char)n[0] == 0) n.erase(0, 1);
  std::string e = interno.substr(exp.inicio, exp.largo);
  while (e.size() > 1 && (unsigned char)e[0] == 0) e.erase(0, 1);
  if (n.size() < 256 || n.size() > 1024) {
    error = "el tamano de la clave publica no es razonable";
    return false;
  }
  if (e.empty() || e.size() > 4) {
    error = "el exponente de la clave publica no es valido";
    return false;
  }
  modulo.clear();
  for (size_t i = n.size(); i-- > 0;) {
    size_t idx = (n.size() - 1 - i) / 4;
    if (modulo.size() <= idx) modulo.push_back(0);
    modulo[idx] |= ((uint32_t)(unsigned char)n[i]) << (8 * ((n.size() - 1 - i) % 4));
  }
  quitarCeros(modulo);
  exponente.clear();
  uint64_t valor = 0;
  for (unsigned char c : e) valor = (valor << 8) | c;
  while (valor) {
    exponente.push_back((uint32_t)(valor & 0xFFFFFFFFu));
    valor >>= 32;
  }
  quitarCeros(exponente);
  if (exponente.empty()) {
    error = "el exponente de la clave publica es cero";
    return false;
  }
  return true;
}

// DigestInfo de SHA-256 (prefijo DER + 32 bytes del resumen).
const unsigned char kDigestInfoSha256[] = {0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86,
                                           0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01, 0x05,
                                           0x00, 0x04, 0x20};

}  // namespace

bool verificarFirmaRsaSha256(const std::string& datos, const std::string& firma,
                             const std::string& clavePublicaDer, std::string& error) {
  error.clear();
  Num modulo, exponente;
  if (!leerClavePublica(clavePublicaDer, modulo, exponente, error)) return false;

  const size_t tamClave = modulo.size() * 4;
  if (firma.size() != tamClave) {
    error = "la firma no tiene el tamano de la clave";
    return false;
  }
  // La firma no puede ser mayor o igual que el modulo.
  Num s;
  for (size_t i = firma.size(); i-- > 0;) {
    size_t idx = (firma.size() - 1 - i) / 4;
    if (s.size() <= idx) s.push_back(0);
    s[idx] |= ((uint32_t)(unsigned char)firma[i]) << (8 * ((firma.size() - 1 - i) % 4));
  }
  quitarCeros(s);
  if (s.empty() || comparar(s, modulo) >= 0) {
    error = "la firma esta fuera de rango";
    return false;
  }

  Num m = potenciaModular(s, exponente, modulo);
  // Se rellena a la izquierda hasta el tamano de la clave.
  std::string em(tamClave, '\0');
  for (size_t i = 0; i < m.size(); i++) {
    for (int b = 0; b < 4; b++) {
      size_t pos = tamClave - 1 - (i * 4 + (size_t)b);
      if (pos < tamClave) em[pos] = (char)((m[i] >> (8 * b)) & 0xFF);
    }
  }

  const size_t largoResumen = sizeof kDigestInfoSha256 + 32;
  if (tamClave < largoResumen + 11) {
    error = "la clave es demasiado corta para esta firma";
    return false;
  }
  const size_t relleno = tamClave - largoResumen - 3;
  if ((unsigned char)em[0] != 0x00 || (unsigned char)em[1] != 0x01) {
    error = "la firma no tiene el formato esperado";
    return false;
  }
  for (size_t i = 0; i < relleno; i++) {
    if ((unsigned char)em[2 + i] != 0xFF) {
      error = "el relleno de la firma no es valido";
      return false;
    }
  }
  if ((unsigned char)em[2 + relleno] != 0x00) {
    error = "la firma no separa el relleno del resumen";
    return false;
  }
  size_t pos = 3 + relleno;
  for (size_t i = 0; i < sizeof kDigestInfoSha256; i++) {
    if ((unsigned char)em[pos + i] != kDigestInfoSha256[i]) {
      error = "la firma no es de SHA-256";
      return false;
    }
  }
  pos += sizeof kDigestInfoSha256;
  std::string resumen = sha256Hex(datos);
  std::string esperado;
  for (size_t i = 0; i < 32; i++) {
    unsigned int byte = 0;
    sscanf(resumen.substr(i * 2, 2).c_str(), "%2x", &byte);
    esperado.push_back((char)byte);
  }
  for (size_t i = 0; i < 32; i++) {
    if (em[pos + i] != esperado[i]) {
      error = "el resumen de la firma no coincide con el archivo";
      return false;
    }
  }
  return true;
}

}  // namespace correo
