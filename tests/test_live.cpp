// Pruebas contra servidores de correo reales.
// Se activan con variables de entorno; si no estan, no se ejecutan.
//   CORREO_IMAP_HOST, CORREO_IMAP_PORT, CORREO_IMAP_TLS (1/0)
//   CORREO_SMTP_HOST, CORREO_SMTP_PORT, CORREO_SMTP_TLS, CORREO_SMTP_STARTTLS
//   CORREO_USER, CORREO_PASS_FILE (ruta de un archivo con la contrasena)
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <string>
#include <thread>

#include "imap.h"
#include "message.h"
#include "smtp.h"
#include "test_framework.h"
#include "util.h"

using namespace correo;

namespace {

std::string env(const char* name) {
  const char* v = getenv(name);
  return v ? v : "";
}

std::string readPassword() {
  std::string path = env("CORREO_PASS_FILE");
  if (path.empty()) return "";
  std::ifstream is(path.c_str(), std::ios::binary);
  if (!is) return "";
  std::string s((std::istreambuf_iterator<char>(is)), std::istreambuf_iterator<char>());
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  return s;
}

bool liveConfigured() {
  return !env("CORREO_IMAP_HOST").empty() && !readPassword().empty();
}

}  // namespace

TEST(live_tls_handshake_sin_credenciales) {
  // Comprueba solo el saludo cifrado y CAPABILITY contra servidores publicos reales.
  if (env("CORREO_LIVE_TLS").empty()) {
    printf("   (omitida: falta CORREO_LIVE_TLS)\n");
    return;
  }
  std::string err;
  bool ok = false;
  for (int intento = 1; intento <= 3 && !ok; intento++) {
    if (intento > 1) std::this_thread::sleep_for(std::chrono::seconds(2));
    ImapClient gmail("imap.gmail.com", 993, true, "x@example.com", "no-es-clave", 20000);
    err.clear();
    ok = gmail.connect(err);
    gmail.logout();
  }
  printf("   imap.gmail.com: %s %s\n", ok ? "conecto" : "FALLO", err.c_str());
  std::string err2;
  bool ok2 = false;
  for (int intento = 1; intento <= 3 && !ok2; intento++) {
    if (intento > 1) std::this_thread::sleep_for(std::chrono::seconds(2));
    ImapClient propio("mail.olproducciones.com", 993, true, "x@example.com", "no-es-clave", 20000);
    err2.clear();
    ok2 = propio.connect(err2);
    propio.logout();
  }
  printf("   mail.olproducciones.com: %s %s\n", ok2 ? "conecto" : "FALLO", err2.c_str());
  CHECK(ok);
  CHECK(ok2);
}

TEST(live_imap_cuenta_real) {
  if (!liveConfigured()) {
    printf("   (omitida: faltan variables de entorno)\n");
    return;
  }
  std::string host = env("CORREO_IMAP_HOST");
  int port = atoi(env("CORREO_IMAP_PORT").c_str());
  if (!port) port = 993;
  bool tls = env("CORREO_IMAP_TLS") != "0";
  std::string user = env("CORREO_USER");
  std::string pass = readPassword();
  std::string err;
  ImapClient c(host, port, tls, user, pass, 30000);
  CHECK(c.connect(err));
  if (!c.isConnected()) { printf("   error de conexion: %s\n", err.c_str()); return; }
  CHECK(c.login(err));
  if (!err.empty()) printf("   error de acceso: %s\n", err.c_str());
  std::vector<MailboxInfo> boxes;
  CHECK(c.list(boxes, err));
  printf("   %zu buzones: ", boxes.size());
  for (size_t i = 0; i < boxes.size() && i < 12; i++) printf("[%s] ", boxes[i].name.c_str());
  printf("\n");
  MailboxInfo sel;
  CHECK(c.select("INBOX", true, sel, err));
  printf("   INBOX: %u mensajes, %u sin leer\n", sel.messages, sel.unseen);
  if (sel.messages > 0) {
    uint32_t from = sel.messages > 5 ? sel.messages - 4 : 1;
    std::vector<MessageSummary> sums;
    CHECK(c.fetchSummaries(from, sel.messages, sums, err));
    printf("   %zu resumenes leidos\n", sums.size());
    if (!sums.empty()) {
      const auto& s = sums.back();
      printf("   ultimo: de=%s asunto=%s fecha=%s\n", s.fromAddr.c_str(), s.subject.c_str(),
             formatDateLocal(s.date, true).c_str());
      FullMessage full;
      if (c.fetchMessage(s.uid, full, err)) {
        printf("   cuerpo: %zu caracteres, %zu adjuntos\n", full.bodyText.size(),
               full.attachments.size());
        CHECK(!full.bodyText.empty());
      } else {
        printf("   no se pudo leer el mensaje: %s\n", err.c_str());
        CHECK(false);
      }
    }
  }
  SearchQuery q;
  q.subject = "prueba";
  std::vector<uint32_t> uids;
  CHECK(c.search(q, uids, err));
  printf("   busqueda 'prueba' en INBOX: %zu resultados\n", uids.size());
  c.logout();
}

TEST(live_smtp_cuenta_real) {
  if (!liveConfigured() || env("CORREO_SMTP_HOST").empty()) {
    printf("   (omitida: faltan variables de entorno)\n");
    return;
  }
  std::string host = env("CORREO_SMTP_HOST");
  int port = atoi(env("CORREO_SMTP_PORT").c_str());
  if (!port) port = 465;
  bool tls = env("CORREO_SMTP_TLS") != "0";
  bool startTls = env("CORREO_SMTP_STARTTLS") == "1";
  std::string user = env("CORREO_USER");
  std::string pass = readPassword();
  std::string err;
  SmtpClient c(host, port, tls, startTls, user, pass, 30000);
  CHECK(c.connect(err));
  if (!err.empty()) printf("   error de conexion: %s\n", err.c_str());
  CHECK(c.auth(err));
  if (!err.empty()) printf("   error de acceso: %s\n", err.c_str());
  if (err.empty() && env("CORREO_LIVE_SEND") == "1") {
    OutgoingMessage m;
    m.fromName = "Prueba OL Producciones";
    m.fromAddr = user;
    m.to = user;
    m.subject = "Prueba automatica de OL Producciones";
    m.bodyText = "Mensaje de prueba enviado por el gestor de correos OL Producciones.";
    std::string raw = buildMimeMessage(m);
    CHECK(c.sendMail(user, {user}, raw, err));
    printf("   envio a si mismo: %s\n", err.empty() ? "correcto" : err.c_str());
  }
  c.close();
}

TEST(live_envio_y_lectura_del_propio_mensaje) {
  if (!liveConfigured() || env("CORREO_LIVE_SEND") != "1") {
    printf("   (omitida: falta CORREO_LIVE_SEND=1)\n");
    return;
  }
  std::string host = env("CORREO_IMAP_HOST");
  int port = atoi(env("CORREO_IMAP_PORT").c_str());
  if (!port) port = 993;
  bool tls = env("CORREO_IMAP_TLS") != "0";
  std::string user = env("CORREO_USER");
  std::string pass = readPassword();
  std::string err;

  OutgoingMessage m;
  m.fromName = "Prueba OL Producciones";
  m.fromAddr = user;
  m.to = user;
  m.subject = "Prueba automatica del gestor de correo";
  m.bodyText = "Mensaje de prueba con acentos: cancion, corazon, nino.\nSegunda linea.";
  OutgoingAttachment a;
  a.filename = "nota de prueba.txt";
  a.contentType = "text/plain; charset=UTF-8";
  a.data = "Adjunto de prueba";
  m.attachments.push_back(a);
  std::string raw = buildMimeMessage(m);

  SmtpClient smtp(env("CORREO_SMTP_HOST"), atoi(env("CORREO_SMTP_PORT").c_str()),
                  env("CORREO_SMTP_TLS") != "0", env("CORREO_SMTP_STARTTLS") == "1", user, pass, 30000);
  CHECK(smtp.connect(err));
  CHECK(smtp.auth(err));
  CHECK(smtp.sendMail(user, {user}, raw, err));
  printf("   envio: %s\n", err.empty() ? "aceptado por el servidor" : err.c_str());
  smtp.close();

  ImapClient imap(host, port, tls, user, pass, 30000);
  CHECK(imap.connect(err));
  CHECK(imap.login(err));
  MailboxInfo sel;
  CHECK(imap.select("INBOX", true, sel, err));
  SearchQuery q;
  q.subject = "Prueba automatica del gestor";
  std::vector<uint32_t> uids;
  CHECK(imap.search(q, uids, err));
  printf("   encontrados por busqueda: %zu\n", uids.size());
  CHECK(!uids.empty());
  if (!uids.empty()) {
    FullMessage full;
    CHECK(imap.fetchMessage(uids.back(), full, err));
    printf("   cuerpo recibido: %zu caracteres, adjuntos: %zu\n", full.bodyText.size(),
           full.attachments.size());
    CHECK(full.bodyText.find("acentos") != std::string::npos);
    CHECK_INT((long)full.attachments.size(), 1);
    if (!full.attachments.empty()) {
      std::string bytes;
      CHECK(imap.fetchPart(uids.back(), full.attachments[0].partId, bytes, err));
      CHECK_STR(bytes, "Adjunto de prueba");
      printf("   adjunto descargado: %zu bytes, nombre '%s'\n", bytes.size(),
             full.attachments[0].filename.c_str());
    }
  }
  imap.logout();
}

TEST(live_borrador_en_el_servidor) {
  if (!liveConfigured() || env("CORREO_LIVE_SEND") != "1") {
    printf("   (omitida: falta CORREO_LIVE_SEND=1)\n");
    return;
  }
  std::string host = env("CORREO_IMAP_HOST");
  int port = atoi(env("CORREO_IMAP_PORT").c_str());
  if (!port) port = 993;
  bool tls = env("CORREO_IMAP_TLS") != "0";
  std::string user = env("CORREO_USER");
  std::string pass = readPassword();
  std::string err;
  OutgoingMessage m;
  m.fromName = "Prueba OL Producciones";
  m.fromAddr = user;
  m.to = user;
  m.subject = "Borrador de prueba del gestor";
  m.bodyText = "Borrador que el programa guarda en el servidor.";
  std::string raw = buildMimeMessage(m);

  ImapClient imap(host, port, tls, user, pass, 30000);
  CHECK(imap.connect(err));
  CHECK(imap.login(err));
  std::vector<MailboxInfo> boxes;
  CHECK(imap.list(boxes, err));
  FolderSet folders = resolveFolders(boxes);
  printf("   carpetas: enviados='%s' borradores='%s' papelera='%s'\n",
         folders.sent.c_str(), folders.drafts.c_str(), folders.trash.c_str());
  CHECK(!folders.drafts.empty());
  if (folders.drafts.empty()) { imap.logout(); return; }
  CHECK(imap.append(folders.drafts, {"\\Draft", "\\Seen"}, raw, err));
  MailboxInfo sel;
  CHECK(imap.select(folders.drafts, false, sel, err));
  SearchQuery q;
  q.subject = "Borrador de prueba del gestor";
  std::vector<uint32_t> uids;
  CHECK(imap.search(q, uids, err));
  printf("   borradores encontrados: %zu\n", uids.size());
  CHECK(!uids.empty());
  for (uint32_t uid : uids) CHECK(imap.deleteMessages({uid}, std::string(), err));
  imap.logout();
}
