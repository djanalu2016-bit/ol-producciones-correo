// Operaciones de alto nivel que usa la interfaz: cada una abre su conexion.
#pragma once
#include <string>
#include <vector>

#include "account.h"
#include "imap.h"
#include "message.h"

namespace correo {

class MailService {
 public:
  explicit MailService(const Account& account) : account_(account) {}

  bool testConnection(std::string& err);
  bool listFolders(std::vector<MailboxInfo>& out, std::string& err);
  bool loadMessages(const std::string& folder, int limit, std::vector<MessageSummary>& out,
                    std::string& err);
  bool loadMessage(const std::string& folder, uint32_t uid, FullMessage& out, std::string& err);
  bool downloadAttachment(const std::string& folder, uint32_t uid, const AttachmentInfo& att,
                          const std::string& targetPath, std::string& err);
  bool search(const std::string& folder, const SearchQuery& q, std::vector<MessageSummary>& out,
              std::string& err);
  bool send(const OutgoingMessage& msg, std::string& err);
  bool saveDraft(const OutgoingMessage& msg, std::string& err);
  bool markSeen(const std::string& folder, uint32_t uid, bool seen, std::string& err);
  bool removeMessage(const std::string& folder, uint32_t uid, std::string& err);
  const Account& account() const { return account_; }

 private:
  bool connectAndLogin(ImapClient& imap, FolderSet& folders, std::string& err);
  // Lo que se manda como secreto al servidor: la contrasena, o el permiso de
  // Google con el prefijo "oauth2:" cuando la cuenta entra con Google.
  std::string authSecret() const;

  Account account_;
};

}  // namespace correo
