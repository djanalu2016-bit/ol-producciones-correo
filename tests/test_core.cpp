#include <ctime>

#include "account.h"
#include "imap.h"
#include "message.h"
#include "oauth.h"
#include "test_framework.h"
#include "util.h"

using namespace correo;

TEST(base64_ida_y_vuelta) {
  CHECK_STR(base64Encode("hola"), "aG9sYQ==");
  std::string out;
  CHECK(base64Decode("aG9sYQ==", out));
  CHECK_STR(out, "hola");
  std::string bin;
  for (int i = 0; i < 256; i++) bin.push_back((char)i);
  std::string dec;
  base64Decode(base64Encode(bin), dec);
  CHECK_STR(dec, bin);
  std::string accented = "Cancion de otono: nandu con tildes: \xC3\xB1\xC3\xA1\xC3\xA9";
  std::string dec2;
  base64Decode(base64Encode(accented), dec2);
  CHECK_STR(dec2, accented);
}

TEST(quoted_printable) {
  CHECK_STR(qpDecode("Canci=C3=B3n"), "Canci\xC3\xB3n");
  CHECK_STR(qpDecode("linea larga=\r\ncontinuada"), "linea largacontinuada");
  std::string enc = qpEncode("Canci\xC3\xB3n de oto\xC3\xB1o");
  CHECK_STR(qpDecode(enc), "Canci\xC3\xB3n de oto\xC3\xB1o");
}

TEST(rfc2047) {
  CHECK_STR(decodeRfc2047("=?UTF-8?B?Q2FuY2nDs24=?="), "Canci\xC3\xB3n");
  CHECK_STR(decodeRfc2047("=?ISO-8859-1?Q?Canci=F3n?="), "Canci\xC3\xB3n");
  CHECK_STR(decodeRfc2047("=?UTF-8?Q?Hola=20mundo?="), "Hola mundo");
  CHECK_STR(decodeRfc2047("sin codificar"), "sin codificar");
  CHECK_STR(decodeRfc2047("=?UTF-8?B?Q2Fu?= =?UTF-8?B?Y2nDs24=?="), "Canci\xC3\xB3n");
  std::string enc = encodeRfc2047("Coraz\xC3\xB3n Apasionado");
  CHECK_STR(decodeRfc2047(enc), "Coraz\xC3\xB3n Apasionado");
}

TEST(charsets) {
  std::string latin1 = "Canci\xF3n";
  CHECK_STR(toUtf8(latin1, "iso-8859-1"), "Canci\xC3\xB3n");
  std::string cp1252 = "comillas \x93" "dobles" "\x94";
  CHECK_STR(toUtf8(cp1252, "windows-1252"), "comillas \xE2\x80\x9C" "dobles" "\xE2\x80\x9D");
  CHECK_STR(sanitizeUtf8("bien \xC3\xA1"), "bien \xC3\xA1");
}

TEST(utf16_ida_y_vuelta) {
  std::string s = "Renu\xC3\xA9vate FM \xC3\xB1";
  std::wstring w = utf8ToWide(s);
  CHECK_STR(wideToUtf8(w), s);
}

TEST(html_a_texto) {
  std::string html =
      "<html><head><style>p{color:red}</style></head><body><p>Hola&nbsp;Ana</p>"
      "<div>Segunda <b>l\xC3\xADnea</b></div><br><script>alert(1)</script>Fin &amp; fin</body></html>";
  std::string txt = htmlToText(html);
  CHECK(txt.find("Hola Ana") != std::string::npos);
  CHECK(txt.find("Segunda l\xC3\xADnea") != std::string::npos);
  CHECK(txt.find("Fin & fin") != std::string::npos);
  CHECK(txt.find("alert") == std::string::npos);
  CHECK(txt.find("color:red") == std::string::npos);
}

TEST(fechas) {
  std::time_t t = parseRfc5322Date("Wed, 09 Dec 2026 19:05:06 -0500");
  CHECK(t > 0);
  std::time_t t2 = parseRfc5322Date("9 Dec 2026 19:05:06 +0000");
  CHECK_INT((long)(t2 - t), -5 * 3600);
}

TEST(parseo_de_mensaje_multipart) {
  std::string raw =
      "From: =?UTF-8?B?UmVudcOpdmF0ZSBGTSBub3RpY2lhcw==?= <contacto@olproducciones.com>\r\n"
      "To: Ana <dj.analu2016@gmail.com>\r\n"
      "Subject: =?UTF-8?Q?Aviso_de_prueba_con_acentos?=\r\n"
      "Date: Wed, 09 Dec 2026 19:05:06 -0500\r\n"
      "MIME-Version: 1.0\r\n"
      "Content-Type: multipart/mixed; boundary=\"XYZ\"\r\n"
      "\r\n"
      "--XYZ\r\n"
      "Content-Type: text/plain; charset=UTF-8\r\n"
      "Content-Transfer-Encoding: base64\r\n"
      "\r\n"
      "SG9sYSBBbmEsIGVzdGUgZXMgdW4gbWVuc2FqZSBkZSBwcnVlYmEu\r\n"
      "--XYZ\r\n"
      "Content-Type: application/pdf; name=\"informe.pdf\"\r\n"
      "Content-Disposition: attachment; filename=\"informe.pdf\"\r\n"
      "Content-Transfer-Encoding: base64\r\n"
      "\r\n"
      "JVBERi0xLjQK\r\n"
      "--XYZ--\r\n";
  ParsedMessage m;
  std::string err;
  CHECK(parseMessage(raw, m, err));
  CHECK_STR(m.subject, "Aviso de prueba con acentos");
  CHECK_STR(m.fromAddr, "contacto@olproducciones.com");
  CHECK_STR(m.fromName, "Renu\xC3\xA9vate FM noticias");
  CHECK_STR(m.toText, "Ana <dj.analu2016@gmail.com>");
  CHECK_STR(m.bodyText, "Hola Ana, este es un mensaje de prueba.");
  CHECK_INT((long)m.attachments.size(), 1);
  CHECK_STR(m.attachments[0].filename, "informe.pdf");
  CHECK_STR(m.attachments[0].partId, "2");
}

TEST(construir_y_releer_mensaje) {
  OutgoingMessage m;
  m.fromName = "Ana N\xC3\xBA\xC3\xB1" "ez";
  m.fromAddr = "contacto@olproducciones.com";
  m.to = "dj.analu2016@gmail.com";
  m.cc = "programas@olproducciones.com";
  m.subject = "Prueba con acentos y \xC3\xB1";
  m.bodyText = "Hola, esto es una prueba.\nSegunda l\xC3\xADnea con acentuaci\xC3\xB3n.";
  OutgoingAttachment a;
  a.filename = "saludo.txt";
  a.contentType = "text/plain";
  a.data = "contenido del adjunto";
  m.attachments.push_back(a);
  std::string raw = buildMimeMessage(m);
  ParsedMessage p;
  std::string err;
  CHECK(parseMessage(raw, p, err));
  CHECK_STR(p.subject, "Prueba con acentos y \xC3\xB1");
  CHECK_STR(p.bodyText, m.bodyText);
  CHECK_INT((long)p.attachments.size(), 1);
  CHECK_STR(p.attachments[0].filename, "saludo.txt");
  CHECK(raw.find("\r\n") != std::string::npos);
}

TEST(nombres_de_buzon_utf7) {
  CHECK_STR(ImapClient::encodeMailboxName("INBOX"), "INBOX");
  CHECK_STR(ImapClient::decodeMailboxName("INBOX"), "INBOX");
  std::string enc = ImapClient::encodeMailboxName("Enviados \xC3\xB1");
  CHECK(enc.find('&') != std::string::npos);
  CHECK_STR(ImapClient::decodeMailboxName(enc), "Enviados \xC3\xB1");
  CHECK_STR(ImapClient::decodeMailboxName("A&-B"), "A&B");
}

TEST(cuentas_por_defecto) {
  Account g = Account::newForEmail("dj.analu2016@gmail.com");
  CHECK_STR(g.imapHost, "imap.gmail.com");
  CHECK_INT(g.imapPort, 993);
  CHECK_STR(g.smtpHost, "smtp.gmail.com");
  CHECK(g.isGmail());
  Account o = Account::newForEmail("contacto@olproducciones.com");
  CHECK_STR(o.imapHost, "mail.olproducciones.com");
  CHECK(!o.isGmail());
  std::string prot = protectSecret("clave secreta \xC3\xB1");
  CHECK(prot != "clave secreta \xC3\xB1");
  CHECK_STR(unprotectSecret(prot), "clave secreta \xC3\xB1");
}

TEST(google_pkce) {
  // Ejemplo oficial del RFC 7636, para comprobar que el calculo es el correcto.
  std::string ver = "dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk";
  CHECK_STR(oauthPkceChallenge(ver), "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM");
  std::string generado = oauthPkceVerifier();
  CHECK(generado.size() >= 43);
  CHECK(generado.size() <= 128);
  CHECK(generado.find('+') == std::string::npos);
  CHECK(generado.find('/') == std::string::npos);
  CHECK(generado.find('=') == std::string::npos);
}

TEST(google_direccion_de_entrada) {
  std::string url = oauthAuthUrl("abc.apps.googleusercontent.com", "http://127.0.0.1:51234/",
                                 "DESAFIO", "estado1");
  CHECK(url.find("client_id=abc.apps.googleusercontent.com") != std::string::npos);
  CHECK(url.find("redirect_uri=http%3A%2F%2F127.0.0.1%3A51234%2F") != std::string::npos);
  CHECK(url.find("scope=https%3A%2F%2Fmail.google.com%2F") != std::string::npos);
  CHECK(url.find("code_challenge_method=S256") != std::string::npos);
  CHECK(url.find("access_type=offline") != std::string::npos);
  CHECK(url.find("state=estado1") != std::string::npos);
}

TEST(google_respuesta_del_navegador) {
  std::string code, state, error;
  CHECK(oauthParseRedirect("code=4%2Fabc&state=estado1", code, state, error));
  CHECK_STR(code, "4/abc");
  CHECK_STR(state, "estado1");
  CHECK(error.empty());
  std::string code2, state2, error2;
  CHECK(oauthParseRedirect("error=access_denied", code2, state2, error2));
  CHECK_STR(error2, "access_denied");
  CHECK(code2.empty());
}

TEST(google_permisos) {
  std::string json =
      "{\"access_token\":\"ya29.abc\",\"expires_in\":3599,\"refresh_token\":\"1//xyz\","
      "\"token_type\":\"Bearer\",\"scope\":\"https://mail.google.com/\"}";
  OAuthTokens tok;
  std::string err;
  CHECK(oauthParseTokens(json, tok, err));
  CHECK_STR(tok.accessToken, "ya29.abc");
  CHECK_STR(tok.refreshToken, "1//xyz");
  CHECK(tok.expiresAt > (long long)time(nullptr));
  OAuthTokens malo;
  std::string err2;
  CHECK(!oauthParseTokens("{\"error\":\"invalid_grant\"}", malo, err2));
  CHECK_STR(err2, "invalid_grant");
}

TEST(google_xoauth2) {
  std::string b64 = oauthXoauth2("contacto@olproducciones.com", "ya29.abc");
  std::string plano;
  CHECK(base64Decode(b64, plano));
  CHECK_STR(plano, "user=contacto@olproducciones.com\x01auth=Bearer ya29.abc\x01\x01");
}
