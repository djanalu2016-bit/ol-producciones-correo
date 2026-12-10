// Cliente IMAP4rev1 propio (solo lo que necesita el gestor de correo).
#pragma once
#include <cstdint>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include "stream.h"

namespace correo {

struct MailboxInfo {
  std::string name;      // nombre ya decodificado (UTF-8)
  std::vector<std::string> flags;  // \Sent, \Drafts, \Trash, \HasNoChildren...
  char delimiter = '/';
  uint32_t messages = 0;
  uint32_t unseen = 0;
  uint32_t uidNext = 0;
  uint32_t uidValidity = 0;
};

struct AttachmentInfo {
  std::string partId;
  std::string filename;
  std::string contentType;
  uint32_t size = 0;
};

struct MessageSummary {
  uint32_t uid = 0;
  uint32_t seq = 0;
  std::string subject;
  std::string fromName;
  std::string fromAddr;
  std::string toText;
  std::time_t date = 0;
  std::string dateRaw;
  uint32_t size = 0;
  bool seen = false, flagged = false, answered = false, draft = false, deleted = false;
  bool hasAttachments = false;
};

struct FullMessage {
  MessageSummary info;
  std::string bodyText;   // texto legible en UTF-8
  std::string bodyHtml;   // HTML original si lo habia
  std::vector<AttachmentInfo> attachments;
  std::string raw;
};

// Carpetas especiales resueltas a los nombres reales del servidor.
struct FolderSet {
  std::string inbox = "INBOX";
  std::string sent;
  std::string drafts;
  std::string trash;
  bool valid = false;
};

FolderSet resolveFolders(const std::vector<MailboxInfo>& boxes);

struct SearchQuery {
  std::string text, from, subject, to;
  std::string since, before;  // dd-Mon-yyyy
  bool unseenOnly = false;
};

class ImapClient {
 public:
  ImapClient(const std::string& host, int port, bool implicitTls, const std::string& user,
             const std::string& password, int timeoutMs = 45000);
  ~ImapClient();

  bool connect(std::string& err);
  bool login(std::string& err);
  bool list(std::vector<MailboxInfo>& out, std::string& err);
  bool select(const std::string& mailbox, bool readOnly, MailboxInfo& out, std::string& err);
  bool fetchSummaries(uint32_t seqFrom, uint32_t seqTo, std::vector<MessageSummary>& out,
                      std::string& err);
  bool fetchSummariesByUid(const std::vector<uint32_t>& uids, std::vector<MessageSummary>& out,
                           std::string& err);
  bool fetchMessage(uint32_t uid, FullMessage& out, std::string& err);
  bool fetchPart(uint32_t uid, const std::string& partId, std::string& bytes, std::string& err);
  bool search(const SearchQuery& q, std::vector<uint32_t>& uids, std::string& err);
  bool append(const std::string& mailbox, const std::vector<std::string>& flags,
              const std::string& message, std::string& err);
  bool setFlag(uint32_t uid, const std::string& flag, bool add, std::string& err);
  bool copyTo(uint32_t uid, const std::string& mailbox, std::string& err);
  bool deleteMessages(const std::vector<uint32_t>& uids, const std::string& trashMailbox,
                      std::string& err);
  bool logout();
  bool isConnected() const;
  const std::string& lastError() const { return lastError_; }

  // utilidades publicas para pruebas
  static std::string encodeMailboxName(const std::string& utf8);
  static std::string decodeMailboxName(const std::string& imapName);
  static std::string quoteString(const std::string& s);

 private:
  struct Impl;
  std::unique_ptr<Impl> d_;
  std::string lastError_;
};

}  // namespace correo
