// OL Producciones, gestor de correo - utilidades de texto, codificaciones y fechas.
#pragma once
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

namespace correo {

std::string trim(const std::string& s);
std::string trimRight(const std::string& s);
std::string toLower(const std::string& s);
bool iequals(const std::string& a, const std::string& b);
bool iStartsWith(const std::string& s, const std::string& p);
bool iEndsWith(const std::string& s, const std::string& p);
std::vector<std::string> split(const std::string& s, char sep);
std::string join(const std::vector<std::string>& v, const std::string& sep);
std::string replaceAll(const std::string& s, const std::string& from, const std::string& to);
bool isAscii(const std::string& s);

// base64
std::string base64Encode(const std::string& in);
bool base64Decode(const std::string& in, std::string& out);
std::string base64EncodeWrapped(const std::string& in, size_t width);

// quoted-printable
std::string qpDecode(const std::string& in);
std::string qpEncode(const std::string& in);

// RFC 2047 encoded words (=?UTF-8?B?...?= / ?Q?...?=)
std::string decodeRfc2047(const std::string& in);
std::string encodeRfc2047(const std::string& utf8);

// Conversion de juego de caracteres a UTF-8 (utf-8, latin1, windows-1252, ascii).
std::string toUtf8(const std::string& bytes, const std::string& charset);
std::string sanitizeUtf8(const std::string& s);

// UTF-8 <-> UTF-16
std::wstring utf8ToWide(const std::string& s);
std::string wideToUtf8(const std::wstring& s);

// HTML a texto legible por lector de pantalla
std::string htmlToText(const std::string& html);
std::string decodeHtmlEntities(const std::string& s);

// Fechas
std::time_t parseRfc5322Date(const std::string& s);
std::string formatDateLocal(std::time_t t, bool withTime);
std::string rfc5322DateNow();
std::string fileSizeText(uint32_t bytes);

// Encabezados
std::string foldHeader(const std::string& name, const std::string& value, size_t width = 76);
std::string unfoldHeaderValue(const std::string& value);

}  // namespace correo
