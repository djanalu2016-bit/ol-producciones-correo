// Pruebas del protocolo contra un servidor IMAP/SMTP simulado en local:
// comprueban el envio de comandos y el parseo de respuestas reales del protocolo.
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#include "imap.h"
#include "net.h"
#include "smtp.h"
#include "test_framework.h"
#include "util.h"

using namespace correo;

namespace {

class LineReader {
 public:
  explicit LineReader(Socket* s) : s_(s) {}
  bool readLine(std::string& out) {
    out.clear();
    while (true) {
      size_t p = buf_.find('\n');
      if (p != std::string::npos) {
        out = buf_.substr(0, p + 1);
        buf_.erase(0, p + 1);
        return true;
      }
      char tmp[4096];
      int n = s_->readSome(tmp, sizeof tmp);
      if (n <= 0) return false;
      buf_.append(tmp, (size_t)n);
    }
  }
  bool readExactly(size_t n, std::string& out) {
    out.clear();
    while (out.size() < n) {
      if (!buf_.empty()) {
        size_t take = std::min(n - out.size(), buf_.size());
        out.append(buf_, 0, take);
        buf_.erase(0, take);
        continue;
      }
      char tmp[4096];
      int got = s_->readSome(tmp, sizeof tmp);
      if (got <= 0) return false;
      buf_.append(tmp, (size_t)got);
    }
    return true;
  }

 private:
  Socket* s_;
  std::string buf_;
};

struct FakeImap {
  TcpListener listener;
  std::thread th;
  int port = 0;
  std::atomic<bool> ready{false};
  std::string seen;  // comandos recibidos

  bool start(std::string& err) {
    if (!listener.listenOn(0, port, err)) return false;
    th = std::thread([this]() { serve(); });
    return true;
  }
  void join() {
    if (th.joinable()) th.join();
  }

  void serve() {
    Socket c = listener.acceptOne(5000);
    if (!c.valid()) return;
    LineReader r(&c);
    auto send = [&](const std::string& s) { std::string e; c.writeAll(s.data(), s.size(), e); };
    send("* OK [CAPABILITY IMAP4rev1 AUTH=PLAIN UIDPLUS] servidor de prueba\r\n");
    std::string line;
    while (r.readLine(line)) {
      seen += line;
      std::string t = trim(line);
      if (t.empty()) continue;
      size_t sp = t.find(' ');
      std::string tag = t.substr(0, sp);
      std::string rest = sp == std::string::npos ? "" : t.substr(sp + 1);
      std::string up = toLower(rest);
      if (up.rfind("capability", 0) == 0) {
        send("* CAPABILITY IMAP4rev1 AUTH=PLAIN UIDPLUS\r\n" + tag + " OK listo\r\n");
      } else if (up.rfind("login", 0) == 0) {
        if (rest.find("ana@example.com") != std::string::npos &&
            rest.find("secreta") != std::string::npos)
          send(tag + " OK sesion iniciada\r\n");
        else
          send(tag + " NO usuario o clave incorrectos\r\n");
      } else if (up.rfind("list", 0) == 0) {
        send("* LIST (\\HasNoChildren) \"/\" \"INBOX\"\r\n");
        send("* LIST (\\HasNoChildren) \"/\" \"Enviados\"\r\n");
        send("* LIST (\\HasNoChildren) \"/\" \"&APE-Enviados\"\r\n");
        send(tag + " OK listado\r\n");
      } else if (up.rfind("select", 0) == 0 || up.rfind("examine", 0) == 0) {
        send("* 3 EXISTS\r\n");
        send("* 0 RECENT\r\n");
        send("* FLAGS (\\Seen \\Answered \\Flagged \\Deleted \\Draft)\r\n");
        send("* OK [UNSEEN 1] primer no leido\r\n");
        send("* OK [UIDVALIDITY 777] ok\r\n");
        send("* OK [UIDNEXT 4] ok\r\n");
        send(tag + " OK [READ-WRITE] seleccionado\r\n");
      } else if (up.rfind("uid search", 0) == 0) {
        send("* SEARCH 2 3\r\n" + tag + " OK busqueda\r\n");
      } else if (up.rfind("fetch", 0) == 0) {
        send("* 1 FETCH (UID 11 FLAGS (\\Seen) RFC822.SIZE 512 INTERNALDATE \"09-Dec-2026 19:05:06 -0500\" "
             "ENVELOPE (\"Wed, 09 Dec 2026 19:05:06 -0500\" \"=?UTF-8?Q?Bienvenida_a_Renu=C3=A9vate_FM?=\" "
             "((\"Locutora\" NIL \"contacto\" \"olproducciones.com\")) NIL NIL "
             "((\"Ana\" NIL \"dj.analu2016\" \"gmail.com\")) NIL NIL NIL \"<abc@x>\") "
             "BODYSTRUCTURE (\"text\" \"plain\" (\"charset\" \"utf-8\") NIL NIL \"7bit\" 12 1 NIL NIL NIL NIL))\r\n");
        send("* 2 FETCH (UID 12 FLAGS () RFC822.SIZE 900 INTERNALDATE \"09-Dec-2026 20:00:00 -0500\" "
             "ENVELOPE (\"Wed, 09 Dec 2026 20:00:00 -0500\" \"Con adjunto\" "
             "((\"Programas\" NIL \"programas\" \"olproducciones.com\")) NIL NIL "
             "((\"Ana\" NIL \"dj.analu2016\" \"gmail.com\")) NIL NIL NIL NIL) "
             "BODYSTRUCTURE ((\"text\" \"plain\" (\"charset\" \"utf-8\") NIL NIL \"7bit\" 20 1 NIL NIL NIL NIL)"
             "(\"application\" \"pdf\" (\"name\" \"informe.pdf\") NIL NIL \"base64\" 120 NIL "
             "(\"attachment\" (\"filename\" \"informe.pdf\")) NIL NIL) \"mixed\"))\r\n");
        send("* 3 FETCH (UID 13 FLAGS () RFC822.SIZE 100 INTERNALDATE \"09-Dec-2026 21:00:00 -0500\" "
             "ENVELOPE (\"Wed, 09 Dec 2026 21:00:00 -0500\" NIL NIL NIL NIL NIL NIL NIL NIL) "
             "BODYSTRUCTURE (\"text\" \"plain\" NIL NIL NIL \"7bit\" 5 1 NIL NIL NIL NIL))\r\n");
        send(tag + " OK fetch\r\n");
      } else if (up.rfind("uid fetch", 0) == 0) {
        std::string msg =
            "From: Programas <programas@olproducciones.com>\r\n"
            "To: Ana <dj.analu2016@gmail.com>\r\n"
            "Subject: Con adjunto\r\n"
            "Date: Wed, 09 Dec 2026 20:00:00 -0500\r\n"
            "MIME-Version: 1.0\r\n"
            "Content-Type: multipart/mixed; boundary=\"B1\"\r\n"
            "\r\n"
            "--B1\r\n"
            "Content-Type: text/plain; charset=UTF-8\r\n"
            "\r\n"
            "Hola Ana, adjunto va el informe.\r\n"
            "--B1\r\n"
            "Content-Type: application/pdf; name=\"informe.pdf\"\r\n"
            "Content-Disposition: attachment; filename=\"informe.pdf\"\r\n"
            "Content-Transfer-Encoding: base64\r\n"
            "\r\n"
            "JVBERi0xLjQK\r\n"
            "--B1--\r\n";
        char hdr[128];
        snprintf(hdr, sizeof hdr, "* 2 FETCH (UID 12 BODY[] {%zu}\r\n", msg.size());
        send(hdr);
        send(msg);
        send(")\r\n" + tag + " OK fetch\r\n");
      } else if (up.rfind("uid store", 0) == 0) {
        send(tag + " OK guardado\r\n");
      } else if (up.rfind("uid copy", 0) == 0) {
        send(tag + " OK copiado\r\n");
      } else if (up.rfind("uid expunge", 0) == 0 || up.rfind("expunge", 0) == 0) {
        send(tag + " OK borrado\r\n");
      } else if (up.rfind("append", 0) == 0) {
        size_t lb = rest.find('{');
        size_t rb = rest.find('}', lb);
        size_t n = 0;
        if (lb != std::string::npos && rb != std::string::npos)
          n = (size_t)atol(rest.substr(lb + 1, rb - lb - 1).c_str());
        send("+ listo\r\n");
        std::string data;
        r.readExactly(n, data);
        std::string crlf;
        r.readExactly(2, crlf);
        send(tag + " OK guardado en borradores\r\n");
      } else if (up.rfind("logout", 0) == 0) {
        send("* BYE adios\r\n" + tag + " OK logout\r\n");
        break;
      } else {
        send(tag + " BAD comando no soportado\r\n");
      }
    }
    c.close();
  }
};

struct FakeSmtp {
  TcpListener listener;
  std::thread th;
  int port = 0;
  std::string received;
  bool gotMessage = false;

  bool start(std::string& err) {
    if (!listener.listenOn(0, port, err)) return false;
    th = std::thread([this]() { serve(); });
    return true;
  }
  void join() {
    if (th.joinable()) th.join();
  }

  void serve() {
    Socket c = listener.acceptOne(5000);
    if (!c.valid()) return;
    LineReader r(&c);
    auto send = [&](const std::string& s) { std::string e; c.writeAll(s.data(), s.size(), e); };
    send("220 servidor de prueba listo\r\n");
    std::string line;
    bool inData = false;
    while (r.readLine(line)) {
      if (inData) {
        if (line == ".\r\n") {
          inData = false;
          gotMessage = true;
          send("250 2.0.0 aceptado\r\n");
          continue;
        }
        received += line;
        continue;
      }
      std::string up = toLower(trim(line));
      if (up.rfind("ehlo", 0) == 0) send("250-servidor\r\n250 8BITMIME\r\n");
      else if (up.rfind("mail from", 0) == 0) send("250 ok\r\n");
      else if (up.rfind("rcpt to", 0) == 0) send("250 ok\r\n");
      else if (up == "data") { inData = true; send("354 adelante\r\n"); }
      else if (up == "quit") { send("221 adios\r\n"); break; }
      else send("250 ok\r\n");
    }
    c.close();
  }
};

}  // namespace

TEST(imap_contra_servidor_simulado) {
  FakeImap srv;
  std::string err;
  CHECK(srv.start(err));
  if (!srv.port) return;

  ImapClient c("127.0.0.1", srv.port, false, "ana@example.com", "secreta", 5000);
  CHECK(c.connect(err));
  CHECK_STR(err, "");
  CHECK(c.login(err));

  std::vector<MailboxInfo> boxes;
  CHECK(c.list(boxes, err));
  CHECK_INT((long)boxes.size(), 3);
  CHECK_STR(boxes[0].name, "INBOX");
  CHECK_STR(boxes[2].name, "\xC3\xB1" "Enviados");

  MailboxInfo sel;
  CHECK(c.select("INBOX", false, sel, err));
  CHECK_INT(sel.messages, 3);
  CHECK_INT(sel.unseen, 1);
  CHECK_INT(sel.uidNext, 4);

  std::vector<MessageSummary> sums;
  CHECK(c.fetchSummaries(1, 3, sums, err));
  CHECK_INT((long)sums.size(), 3);
  if (sums.size() == 3) {
    CHECK_INT(sums[0].uid, 11);
    CHECK_STR(sums[0].subject, "Bienvenida a Renu\xC3\xA9vate FM");
    CHECK_STR(sums[0].fromAddr, "contacto@olproducciones.com");
    CHECK_STR(sums[0].fromName, "Locutora");
    CHECK(sums[0].seen);
    CHECK(!sums[0].hasAttachments);
    CHECK(sums[0].date > 0);
    CHECK(sums[1].hasAttachments);
    CHECK_INT(sums[1].size, 900);
    CHECK_STR(sums[2].subject, "(sin asunto)");
  }

  SearchQuery q;
  q.subject = "informe";
  std::vector<uint32_t> uids;
  CHECK(c.search(q, uids, err));
  CHECK_INT((long)uids.size(), 2);

  FullMessage full;
  CHECK(c.fetchMessage(12, full, err));
  CHECK_STR(full.bodyText, "Hola Ana, adjunto va el informe.");
  CHECK_INT((long)full.attachments.size(), 1);
  CHECK_STR(full.attachments[0].filename, "informe.pdf");
  CHECK_STR(full.attachments[0].partId, "2");

  CHECK(c.append("Borradores", {"\\Draft"}, "Subject: borrador\r\n\r\ncuerpo\r\n", err));
  CHECK(c.setFlag(12, "\\Seen", true, err));
  CHECK(c.copyTo(12, "Papelera", err));
  CHECK(c.deleteMessages({12}, "Papelera", err));
  c.logout();
  srv.join();
  CHECK(srv.seen.find("UID STORE 12 +FLAGS.SILENT (\\Seen)") != std::string::npos);
  CHECK(srv.seen.find("APPEND") != std::string::npos);
}

TEST(imap_clave_incorrecta) {
  FakeImap srv;
  std::string err;
  CHECK(srv.start(err));
  if (!srv.port) return;
  ImapClient c("127.0.0.1", srv.port, false, "ana@example.com", "otra", 5000);
  CHECK(c.connect(err));
  CHECK(!c.login(err));
  CHECK(!err.empty());
  c.logout();
  srv.join();
}

TEST(smtp_rechaza_login_sin_cifrado) {
  FakeSmtp srv;
  std::string err;
  CHECK(srv.start(err));
  if (!srv.port) return;
  SmtpClient inseguro("127.0.0.1", srv.port, false, false, "ana@example.com", "secreta", 5000);
  std::string err2;
  inseguro.connect(err2);
  CHECK(!inseguro.auth(err2));
  inseguro.close();
  srv.join();
}

TEST(smtp_contra_servidor_simulado) {
  FakeSmtp srv;
  std::string err;
  CHECK(srv.start(err));
  if (!srv.port) return;
  SmtpClient c("127.0.0.1", srv.port, false, false, "", "", 5000);
  CHECK(c.connect(err));
  CHECK(c.auth(err));
  std::string msg = "Subject: prueba\r\n\r\nlinea uno\r\n.punto al inicio\r\nfin\r\n";
  CHECK(c.sendMail("contacto@olproducciones.com", {"dj.analu2016@gmail.com"}, msg, err));
  c.close();
  srv.join();
  CHECK(srv.gotMessage);
  CHECK(srv.received.find("..punto al inicio") != std::string::npos);
}
