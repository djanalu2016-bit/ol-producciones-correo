#include "winpre.h"
#include <windows.h>

#include <string>
#include <thread>

#include "ui.h"
#include "util.h"

namespace correo {
namespace ui {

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
        MailService svc(acct);
        std::string err;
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
