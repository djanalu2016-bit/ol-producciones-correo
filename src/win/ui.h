// Estado e interfaz de la aplicacion de Windows.
#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>

#include <string>
#include <vector>

#include "account.h"
#include "imap.h"
#include "message.h"
#include "service.h"

namespace correo {
namespace ui {

#define WM_APP_JOB_DONE (WM_APP + 11)
#define WM_APP_UPDATE_DONE (WM_APP + 13)

enum JobKind {
  JOB_NONE = 0,
  JOB_TEST_ACCOUNT,
  JOB_FOLDERS,
  JOB_MESSAGES,
  JOB_MESSAGE,
  JOB_SEND,
  JOB_DRAFT,
  JOB_SEARCH,
  JOB_SEEN,
  JOB_DELETE,
  JOB_ATTACHMENT
};

struct Job {
  JobKind kind = JOB_NONE;
  int accountIndex = 0;
  std::string folder;
  uint32_t uid = 0;
  bool seenValue = true;
  bool markSeen = true;
  int limit = 200;
  OutgoingMessage message;
  SearchQuery query;
  AttachmentInfo attachment;
  std::string destDir;
};

struct JobResult {
  JobKind kind = JOB_NONE;
  bool ok = false;
  std::wstring error;
  int accountIndex = 0;
  std::string folder;
  uint32_t uid = 0;
  bool seenValue = true;
  bool markSeen = true;
  std::vector<MailboxInfo> boxes;
  std::vector<MessageSummary> messages;
  FullMessage full;
  std::string savedPath;
};

struct AppState {
  HINSTANCE hinst = nullptr;
  HWND main = nullptr;
  HWND tree = nullptr;
  HWND list = nullptr;
  HWND body = nullptr;
  HWND toolbar = nullptr;
  HWND botones[6] = {};
  HWND status = nullptr;
  HFONT font = nullptr;
  AppConfig cfg;
  int accountIndex = 0;
  int sortColumn = 2;
  bool sortAscending = false;
  std::string folder;
  std::vector<MailboxInfo> boxes;
  std::vector<MessageSummary> messages;
  FullMessage current;
  bool busy = false;
  bool searchResults = false;
  std::wstring searchSummary;
};

extern AppState g_app;
extern bool g_demoMode;
void fillDemoData();

std::wstring widen(const std::string& s);
std::string narrow(const std::wstring& s);

bool createMainWindow(HINSTANCE hinst, int nCmdShow);
void announce(const wchar_t* text);
void setBusy(bool busy, const wchar_t* what);
void launchJob(const Job& job);
void applyJobResult(JobResult* result);
void refreshFolders(int accountIndex);
void refreshMessages();
void openSelectedMessage();
void openCompose(const Account& acct, const MessageSummary* original, bool forward);
void openComposeWith(const Account& acct, const OutgoingMessage& msg);
HWND composeWindow();
bool showAccountsDialog(HWND parent, AppConfig& cfg);bool showSearchDialog(HWND parent, SearchQuery& query, std::string& folder);
void showAttachmentsDialog(HWND parent);
void showAboutDialog(HWND parent);
void showKeysDialog(HWND parent);

// Actualizaciones automaticas.
struct UpdateUiResult {
  int estado = 0;  // 0 sin novedad, 1 nueva descargada, 2 nueva sin descargar, 3 error
  std::string version;
  std::string notas;
  std::string ruta;
  std::wstring error;
};

extern bool g_dialogoPruebaActualizacion;
HWND ventanaActualizacion();
void iniciarComprobacionActualizacion(bool manual);
void aplicarResultadoActualizacion(UpdateUiResult* resultado);
void comprobarActualizacionAlArrancar();
HWND mostrarDialogoActualizacion(const std::wstring& version, const std::wstring& notas,
                                 bool descargada, bool soloPrueba);

}  // namespace ui
}  // namespace correo
