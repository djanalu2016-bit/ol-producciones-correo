#include <cstdlib>
#include "service.h"

#include <cstdio>

#include "smtp.h"
#include "util.h"

namespace correo {

std::string MailService::authSecret() const {
  if (account_.useOAuth && !account_.oauthAccessToken.empty())
    return "oauth2:" + account_.oauthAccessToken;
  return account_.password;
}

bool MailService::connectAndLogin(ImapClient& imap, FolderSet& folders, std::string& err) {
  if (!imap.connect(err)) return false;
  if (!imap.login(err)) {
    if (account_.isGmail() && err.find("AUTHENTICATIONFAILED") != std::string::npos) {
      err = "Gmail rechazo la contrasena. Gmail no acepta la contrasena normal por IMAP: "
            "hay que crear una contrasena de aplicacion en myaccount.google.com/apppasswords";
    }
    return false;
  }
  std::vector<MailboxInfo> boxes;
  if (imap.list(boxes, err)) folders = resolveFolders(boxes);
  if (folders.sent.empty()) folders.sent = account_.sentFolder;
  if (folders.drafts.empty()) folders.drafts = account_.draftsFolder;
  if (folders.trash.empty()) folders.trash = account_.trashFolder;
  return true;
}

bool MailService::testConnection(std::string& err) {
  ImapClient imap(account_.imapHost, account_.imapPort, account_.imapTls, account_.user,
                  authSecret());
  FolderSet folders;
  bool ok = connectAndLogin(imap, folders, err);
  imap.logout();
  return ok;
}

bool MailService::listFolders(std::vector<MailboxInfo>& out, std::string& err) {
  ImapClient imap(account_.imapHost, account_.imapPort, account_.imapTls, account_.user,
                  authSecret());
  if (!imap.connect(err)) return false;
  if (!imap.login(err)) return false;
  bool ok = imap.list(out, err);
  imap.logout();
  return ok;
}

bool MailService::loadMessages(const std::string& folder, int limit,
                               std::vector<MessageSummary>& out, std::string& err) {
  ImapClient imap(account_.imapHost, account_.imapPort, account_.imapTls, account_.user,
                  authSecret());
  FolderSet folders;
  if (!connectAndLogin(imap, folders, err)) return false;
  MailboxInfo sel;
  if (!imap.select(folder, true, sel, err)) { imap.logout(); return false; }
  out.clear();
  if (sel.messages > 0) {
    uint32_t from = 1;
    if (limit > 0 && (uint32_t)limit < sel.messages) from = sel.messages - (uint32_t)limit + 1;
    if (!imap.fetchSummaries(from, sel.messages, out, err)) { imap.logout(); return false; }
  }
  imap.logout();
  return true;
}

bool MailService::loadMessage(const std::string& folder, uint32_t uid, FullMessage& out,
                              std::string& err) {
  ImapClient imap(account_.imapHost, account_.imapPort, account_.imapTls, account_.user,
                  authSecret());
  FolderSet folders;
  if (!connectAndLogin(imap, folders, err)) return false;
  MailboxInfo sel;
  if (!imap.select(folder, false, sel, err)) { imap.logout(); return false; }
  bool ok = imap.fetchMessage(uid, out, err);
  imap.logout();
  return ok;
}

bool MailService::downloadAttachment(const std::string& folder, uint32_t uid,
                                     const AttachmentInfo& att, const std::string& targetPath,
                                     std::string& err) {
  ImapClient imap(account_.imapHost, account_.imapPort, account_.imapTls, account_.user,
                  authSecret());
  FolderSet folders;
  if (!connectAndLogin(imap, folders, err)) return false;
  MailboxInfo sel;
  if (!imap.select(folder, true, sel, err)) { imap.logout(); return false; }
  std::string bytes;
  bool ok = imap.fetchPart(uid, att.partId, bytes, err);
  imap.logout();
  if (!ok) return false;
  FILE* f = fopen(targetPath.c_str(), "wb");
  if (!f) { err = "No se pudo guardar el adjunto en " + targetPath; return false; }
  fwrite(bytes.data(), 1, bytes.size(), f);
  fclose(f);
  return true;
}

bool MailService::search(const std::string& folder, const SearchQuery& q,
                         std::vector<MessageSummary>& out, std::string& err) {
  ImapClient imap(account_.imapHost, account_.imapPort, account_.imapTls, account_.user,
                  authSecret());
  FolderSet folders;
  if (!connectAndLogin(imap, folders, err)) return false;
  MailboxInfo sel;
  if (!imap.select(folder, true, sel, err)) { imap.logout(); return false; }
  std::vector<uint32_t> uids;
  bool ok = imap.search(q, uids, err);
  if (ok && !uids.empty()) {
    if (uids.size() > 300) uids.resize(300);
    ok = imap.fetchSummariesByUid(uids, out, err);
  }
  imap.logout();
  return ok;
}

bool MailService::send(const OutgoingMessage& msg, std::string& err) {
  std::vector<std::string> recipients;
  for (const auto* list : {&msg.to, &msg.cc}) {
    for (const auto& a : parseAddressList(*list)) {
      size_t lt = a.find('<');
      if (lt != std::string::npos) {
        size_t gt = a.find('>', lt);
        if (gt != std::string::npos) recipients.push_back(trim(a.substr(lt + 1, gt - lt - 1)));
      } else if (!trim(a).empty()) {
        recipients.push_back(trim(a));
      }
    }
  }
  if (recipients.empty()) { err = "Falta la direccion del destinatario."; return false; }
  std::string raw = buildMimeMessage(msg);
  SmtpClient smtp(account_.smtpHost, account_.smtpPort, account_.smtpTls, account_.smtpStartTls,
                  account_.user, authSecret());
  if (!smtp.connect(err)) return false;
  if (!smtp.auth(err)) return false;
  if (!smtp.sendMail(account_.email, recipients, raw, err)) return false;
  smtp.close();
  // copia en Enviados
  ImapClient imap(account_.imapHost, account_.imapPort, account_.imapTls, account_.user,
                  authSecret());
  FolderSet folders;
  std::string ignore;
  if (connectAndLogin(imap, folders, ignore)) {
    imap.append(folders.sent.empty() ? account_.sentFolder : folders.sent, {"\\Seen"}, raw, ignore);
    imap.logout();
  }
  return true;
}

bool MailService::saveDraft(const OutgoingMessage& msg, std::string& err) {
  std::string raw = buildMimeMessage(msg);
  ImapClient imap(account_.imapHost, account_.imapPort, account_.imapTls, account_.user,
                  authSecret());
  FolderSet folders;
  if (!connectAndLogin(imap, folders, err)) return false;
  std::string folder = folders.drafts.empty() ? account_.draftsFolder : folders.drafts;
  bool ok = imap.append(folder, {"\\Draft", "\\Seen"}, raw, err);
  imap.logout();
  return ok;
}

bool MailService::markSeen(const std::string& folder, uint32_t uid, bool seen, std::string& err) {
  ImapClient imap(account_.imapHost, account_.imapPort, account_.imapTls, account_.user,
                  authSecret());
  FolderSet folders;
  if (!connectAndLogin(imap, folders, err)) return false;
  MailboxInfo sel;
  if (!imap.select(folder, false, sel, err)) { imap.logout(); return false; }
  bool ok = imap.setFlag(uid, "\\Seen", seen, err);
  imap.logout();
  return ok;
}

bool MailService::removeMessage(const std::string& folder, uint32_t uid, std::string& err) {
  ImapClient imap(account_.imapHost, account_.imapPort, account_.imapTls, account_.user,
                  authSecret());
  FolderSet folders;
  if (!connectAndLogin(imap, folders, err)) return false;
  MailboxInfo sel;
  if (!imap.select(folder, false, sel, err)) { imap.logout(); return false; }
  std::string trash = iequals(folder, folders.trash) ? std::string() : folders.trash;
  bool ok = imap.deleteMessages({uid}, trash, err);
  imap.logout();
  return ok;
}

}  // namespace correo
