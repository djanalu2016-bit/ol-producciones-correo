#include "winpre.h"
#include <windows.h>

#include <string>
#include <thread>

#include <ctime>

#include "oauth_win.h"
#include "ui.h"
#include "util.h"

#ifndef CORREO_GOOGLE_CLIENT_ID
#define CORREO_GOOGLE_CLIENT_ID ""
#endif
#ifndef CORREO_GOOGLE_CLIENT_SECRET
#define CORREO_GOOGLE_CLIENT_SECRET ""
#endif

namespace correo {
namespace ui {

// Antes de conectar: si la cuenta entra con Google y el permiso vencio, se pide
// uno nuevo con el que quedo guardado. Asi Ana no tiene que hacer nada.
static bool prepararCuenta(Account& acct, std::string& err) {
  if (!acct.useOAuth) return true;
  if (CORREO_GOOGLE_CLIENT_ID[0] == 0) {
    err = "Esta instalación no tiene configurado el acceso con Google.";
    return false;
  }
  long long ahora = (long long)time(nullptr);
  if (!acct.oauthAccessToken.empty() && acct.oauthExpiresAt > ahora + 60) return true;
  OAuthTokens t;
  if (!oauthRefresh(CORREO_GOOGLE_CLIENT_ID, CORREO_GOOGLE_CLIENT_SECRET, acct.oauthRefreshToken, t,
                    err))
    return false;
  acct.oauthAccessToken = t.accessToken;
  acct.oauthExpiresAt = t.expiresAt;
  if (!t.refreshToken.empty()) acct.oauthRefreshToken = t.refreshToken;
  return true;
}

void launchJob(const Job& job) {
  HWND target = g_app.main;
  if (!target) return;
  Job* copy = new Job(job);
  std::thread([copy, target]() {
    JobResult* r = new JobResult();
    r->kind = copy->kind;
    r->accountIndex = copy->accountIndex;
    r->folder = copy->folder;
    r->uid = copy->uid;
    r->seenValue = copy->seenValue;
    r->markSeen = copy->markSeen;
    try {
      if (copy->accountIndex >= 0 && copy->accountIndex < (int)g_app.cfg.accounts.size()) {
        Account acct = g_app.cfg.accounts[(size_t)copy->accountIndex];
        std::string err;
        bool cuentaLista = prepararCuenta(acct, err);
        if (cuentaLista && acct.useOAuth) {
          // El permiso nuevo se guarda en la cuenta para no pedirlo en cada tarea.
          Account& guardada = g_app.cfg.accounts[(size_t)copy->accountIndex];
          guardada.oauthAccessToken = acct.oauthAccessToken;
          guardada.oauthExpiresAt = acct.oauthExpiresAt;
          guardada.oauthRefreshToken = acct.oauthRefreshToken;
        }
        if (!cuentaLista) {
          r->ok = false;
        } else {
        MailService svc(acct);
        switch (copy->kind) {
          case JOB_TEST_ACCOUNT:
            r->ok = svc.testConnection(err);
            break;
          case JOB_FOLDERS:
            r->ok = svc.listFolders(r->boxes, err);
            break;
          case JOB_MESSAGES:
            r->ok = svc.loadMessages(copy->folder, copy->limit, r->messages, err);
            break;
          case JOB_MESSAGE:
            r->ok = svc.loadMessage(copy->folder, copy->uid, r->full, err);
            break;
          case JOB_SEND:
            r->ok = svc.send(copy->message, err);
            break;
          case JOB_DRAFT:
            r->ok = svc.saveDraft(copy->message, err);
            break;
          case JOB_SEARCH:
            r->ok = svc.search(copy->folder, copy->query, r->messages, err);
            break;
          case JOB_SEEN:
            r->ok = svc.markSeen(copy->folder, copy->uid, copy->seenValue, err);
            break;
          case JOB_DELETE:
            r->ok = svc.removeMessage(copy->folder, copy->uid, err);
            break;
          case JOB_ATTACHMENT:
            r->ok = svc.downloadAttachment(copy->folder, copy->uid, copy->attachment,
                                           copy->destDir, err);
            r->savedPath = copy->destDir;
            break;
          default:
            err = "Tarea desconocida.";
            break;
        }
        }
        r->error = widen(err);
      } else {
        r->error = L"No hay ninguna cuenta seleccionada.";
      }
    } catch (const std::exception& e) {
      r->ok = false;
      r->error = widen(std::string("Error inesperado: ") + e.what());
    } catch (...) {
      r->ok = false;
      r->error = L"Error inesperado.";
    }
    delete copy;
    PostMessage(target, WM_APP_JOB_DONE, 0, (LPARAM)r);
  }).detach();
}

}  // namespace ui
}  // namespace correo
