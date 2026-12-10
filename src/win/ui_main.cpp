#include "winpre.h"
#include <windows.h>
#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <string>
#include <vector>

#include "resource.h"
#include "ui.h"
#include "util.h"
#include "version.h"

namespace correo {
namespace ui {

AppState g_app;
bool g_demoMode = false;

static const wchar_t* kMainClass = L"OLProduccionesCorreoMain";
static const int kNodeAccount = 0x10000;
static const int kNodeFolder = 0x20000;
static HWND s_bodyLabel = nullptr;
static const int kIdBodyLabel = 2001;

std::wstring widen(const std::string& s) { return utf8ToWide(s); }
std::string narrow(const std::wstring& w) { return wideToUtf8(w); }

static void layoutChildren(HWND hwnd) {
  RECT rc;
  GetClientRect(hwnd, &rc);
  int statusH = 24;
  if (g_app.status) {
    RECT sr;
    GetWindowRect(g_app.status, &sr);
    statusH = sr.bottom - sr.top;
    SendMessageW(g_app.status, WM_SIZE, 0, 0);
    GetClientRect(hwnd, &rc);
  }
  int width = rc.right;
  int height = rc.bottom - statusH;
  int treeW = 270;
  if (width < 700) treeW = 200;
  int listH = (int)(height * 0.48);
  if (listH < 120) listH = 120;
  if (g_app.tree) MoveWindow(g_app.tree, 0, 0, treeW, height, TRUE);
  if (g_app.list) MoveWindow(g_app.list, treeW, 0, width - treeW, listH, TRUE);
  int labelH = 18;
  if (s_bodyLabel) MoveWindow(s_bodyLabel, treeW + 4, listH + 2, width - treeW - 8, labelH, TRUE);
  if (g_app.body)
    MoveWindow(g_app.body, treeW, listH + labelH, width - treeW,
               height - listH - labelH > 0 ? height - listH - labelH : 0, TRUE);
  if (g_app.status) MoveWindow(g_app.status, 0, height, width, statusH, TRUE);
}

void announce(const wchar_t* text) {
  if (!g_app.status) return;
  SendMessageW(g_app.status, SB_SETTEXTW, 0, (LPARAM)text);
  NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, g_app.status, OBJID_CLIENT, CHILDID_SELF);
}

void setBusy(bool busy, const wchar_t* what) {
  g_app.busy = busy;
  if (busy) {
    announce(what ? what : L"Trabajando...");
    SetCursor(LoadCursorW(nullptr, IDC_WAIT));
  } else {
    SetCursor(LoadCursorW(nullptr, IDC_ARROW));
  }
  EnableWindow(g_app.list, !busy);
  EnableWindow(g_app.tree, !busy);
}

static void updateCounts() {
  if (!g_app.status) return;
  wchar_t buf[160];
  swprintf_s(buf, L"%d mensajes", (int)g_app.messages.size());
  SendMessageW(g_app.status, SB_SETTEXTW, 1, (LPARAM)buf);
  std::wstring folderText;
  if (g_app.accountIndex >= 0 && g_app.accountIndex < (int)g_app.cfg.accounts.size())
    folderText = widen(g_app.cfg.accounts[(size_t)g_app.accountIndex].email);
  if (!g_app.folder.empty()) folderText += L" / " + widen(g_app.folder);
  SendMessageW(g_app.status, SB_SETTEXTW, 2, (LPARAM)folderText.c_str());
}

static void showMessageBody() {
  if (!g_app.body) return;
  const FullMessage& m = g_app.current;
  std::wstring text;
  text += L"De: ";
  text += widen(m.info.fromName.empty() ? m.info.fromAddr
                                        : m.info.fromName + " <" + m.info.fromAddr + ">");
  text += L"\r\n";
  text += L"Para: " + widen(m.info.toText) + L"\r\n";
  if (!m.info.date) {
  } else {
    text += L"Fecha: " + widen(formatDateLocal(m.info.date, true)) + L"\r\n";
  }
  text += L"Asunto: " + widen(m.info.subject) + L"\r\n\r\n";
  text += widen(m.bodyText);
  if (!m.attachments.empty()) {
    text += L"\r\n\r\nAdjuntos (" + std::to_wstring(m.attachments.size()) + L"):\r\n";
    for (const auto& a : m.attachments) {
      text += L"- " + widen(a.filename) + L" (" + widen(fileSizeText(a.size)) + L")\r\n";
    }
    text += L"Pulse Control J para guardarlos.\r\n";
  }
  SetWindowTextW(g_app.body, text.c_str());
  SendMessageW(g_app.body, EM_SETSEL, 0, 0);
  SendMessageW(g_app.body, EM_SCROLLCARET, 0, 0);
  NotifyWinEvent(EVENT_OBJECT_VALUECHANGE, g_app.body, OBJID_CLIENT, CHILDID_SELF);
}

static void fillMessageList() {
  if (!g_app.list) return;
  ListView_DeleteAllItems(g_app.list);
  for (size_t i = 0; i < g_app.messages.size(); i++) {
    const MessageSummary& m = g_app.messages[i];
    std::wstring from = widen(m.fromName.empty() ? m.fromAddr : m.fromName);
    if (from.empty()) from = L"(desconocido)";
    std::wstring subject = widen(m.subject);
    if (m.hasAttachments) subject += L" [adjunto]";
    std::wstring date = widen(formatDateLocal(m.date, false));
    std::wstring state = m.seen ? L"Leído" : L"Sin leer";
    LVITEMW item;
    ZeroMemory(&item, sizeof item);
    item.mask = LVIF_TEXT | LVIF_PARAM;
    item.iItem = (int)i;
    item.iSubItem = 0;
    item.pszText = const_cast<wchar_t*>(from.c_str());
    item.lParam = (LPARAM)i;
    int idx = ListView_InsertItem(g_app.list, &item);
    ListView_SetItemText(g_app.list, idx, 1, const_cast<wchar_t*>(subject.c_str()));
    ListView_SetItemText(g_app.list, idx, 2, const_cast<wchar_t*>(date.c_str()));
    ListView_SetItemText(g_app.list, idx, 3, const_cast<wchar_t*>(state.c_str()));
  }
  wchar_t msg[128];
  swprintf_s(msg, L"%d mensajes en la lista", (int)g_app.messages.size());
  announce(msg);
  updateCounts();
  if (!g_app.messages.empty()) {
    ListView_SetItemState(g_app.list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
  }
}

static int selectedMessageIndex() {
  if (!g_app.list) return -1;
  int idx = ListView_GetNextItem(g_app.list, -1, LVNI_SELECTED);
  if (idx < 0 || idx >= (int)g_app.messages.size()) return -1;
  return idx;
}

void refreshFolders(int accountIndex) {
  if (g_demoMode) return;
  if (accountIndex < 0 || accountIndex >= (int)g_app.cfg.accounts.size()) return;
  g_app.accountIndex = accountIndex;
  Job job;
  job.kind = JOB_FOLDERS;
  job.accountIndex = accountIndex;
  setBusy(true, L"Conectando con el servidor de correo...");
  launchJob(job);
}

void refreshMessages() {
  if (g_demoMode) return;
  if (g_app.folder.empty()) return;
  Job job;
  job.kind = JOB_MESSAGES;
  job.accountIndex = g_app.accountIndex;
  job.folder = g_app.folder;
  job.limit = 300;
  setBusy(true, L"Buscando mensajes...");
  launchJob(job);
}

void openSelectedMessage() {
  int idx = selectedMessageIndex();
  if (idx < 0) return;
  Job job;
  job.kind = JOB_MESSAGE;
  job.accountIndex = g_app.accountIndex;
  job.folder = g_app.folder;
  job.uid = g_app.messages[(size_t)idx].uid;
  setBusy(true, L"Abriendo el mensaje...");
  launchJob(job);
}

static void populateTree() {
  if (!g_app.tree) return;
  TreeView_DeleteAllItems(g_app.tree);
  for (size_t i = 0; i < g_app.cfg.accounts.size(); i++) {
    const Account& a = g_app.cfg.accounts[i];
    std::wstring label = widen(a.name.empty() ? a.email : a.name);
    if (label.find(widen(a.email)) == std::wstring::npos) label += L" (" + widen(a.email) + L")";
    TVINSERTSTRUCTW ins;
    ZeroMemory(&ins, sizeof ins);
    ins.hParent = TVI_ROOT;
    ins.hInsertAfter = TVI_LAST;
    ins.item.mask = TVIF_TEXT | TVIF_PARAM;
    ins.item.pszText = const_cast<wchar_t*>(label.c_str());
    ins.item.lParam = kNodeAccount + (LPARAM)i;
    HTREEITEM h = (HTREEITEM)SendMessageW(g_app.tree, TVM_INSERTITEMW, 0, (LPARAM)&ins);
    if (i == 0 && h) SendMessageW(g_app.tree, TVM_SELECTITEM, TVGN_CARET, (LPARAM)h);
  }
}

static void addFolderNodes(HTREEITEM accountNode, int accountIndex,
                           const std::vector<MailboxInfo>& boxes) {
  if (!g_app.tree || !accountNode) return;
  for (const auto& b : boxes) {
    TVINSERTSTRUCTW ins;
    ZeroMemory(&ins, sizeof ins);
    ins.hParent = accountNode;
    ins.hInsertAfter = TVI_LAST;
    ins.item.mask = TVIF_TEXT | TVIF_PARAM;
    std::wstring name = widen(b.name);
    if (b.unseen) name += L" (" + std::to_wstring(b.unseen) + L" sin leer)";
    ins.item.pszText = const_cast<wchar_t*>(name.c_str());
    ins.item.lParam = kNodeFolder + (LPARAM)accountIndex;
    SendMessageW(g_app.tree, TVM_INSERTITEMW, 0, (LPARAM)&ins);
  }
}

static HTREEITEM findAccountNode(int accountIndex) {
  HTREEITEM h = (HTREEITEM)SendMessageW(g_app.tree, TVM_GETNEXTITEM, TVGN_ROOT, 0);
  while (h) {
    TVITEMW item;
    ZeroMemory(&item, sizeof item);
    item.mask = TVIF_PARAM;
    item.hItem = h;
    SendMessageW(g_app.tree, TVM_GETITEMW, 0, (LPARAM)&item);
    if (item.lParam == kNodeAccount + accountIndex) return h;
    h = (HTREEITEM)SendMessageW(g_app.tree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)h);
  }
  return nullptr;
}

static void selectFolder(const std::string& name) {
  HTREEITEM h = (HTREEITEM)SendMessageW(g_app.tree, TVM_GETNEXTITEM, TVGN_CARET, 0);
  if (!h) return;
  h = (HTREEITEM)SendMessageW(g_app.tree, TVM_GETNEXTITEM, TVGN_CHILD, (LPARAM)h);
  while (h) {
    TVITEMW item;
    ZeroMemory(&item, sizeof item);
    wchar_t buf[256] = {0};
    item.mask = TVIF_TEXT;
    item.hItem = h;
    item.pszText = buf;
    item.cchTextMax = 255;
    SendMessageW(g_app.tree, TVM_GETITEMW, 0, (LPARAM)&item);
    std::wstring text = buf;
    std::wstring target = widen(name);
    if (text == target || text.rfind(target + L" ", 0) == 0) {
      SendMessageW(g_app.tree, TVM_SELECTITEM, TVGN_CARET, (LPARAM)h);
      return;
    }
    h = (HTREEITEM)SendMessageW(g_app.tree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)h);
  }
}

void applyJobResult(JobResult* r) {
  if (!r) return;
  setBusy(false, L"");
  switch (r->kind) {
    case JOB_FOLDERS: {
      if (!r->ok) {
        std::wstring msg = L"No se pudieron leer las carpetas.\r\n\r\n" + r->error;
        MessageBoxW(g_app.main, msg.c_str(), L"OL Producciones", MB_ICONERROR | MB_OK);
        announce(L"No se pudieron leer las carpetas.");
        break;
      }
      g_app.boxes = r->boxes;
      HTREEITEM node = findAccountNode(r->accountIndex);
      if (node) {
        SendMessageW(g_app.tree, TVM_EXPAND, TVE_EXPAND, (LPARAM)node);
        // limpia hijos anteriores
        HTREEITEM child = (HTREEITEM)SendMessageW(g_app.tree, TVM_GETNEXTITEM, TVGN_CHILD, (LPARAM)node);
        while (child) {
          HTREEITEM next = (HTREEITEM)SendMessageW(g_app.tree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)child);
          SendMessageW(g_app.tree, TVM_DELETEITEM, 0, (LPARAM)child);
          child = next;
        }
        addFolderNodes(node, r->accountIndex, g_app.boxes);
        FolderSet fs = resolveFolders(g_app.boxes);
        std::string target = fs.inbox.empty() ? (g_app.boxes.empty() ? "INBOX" : g_app.boxes[0].name)
                                             : fs.inbox;
        selectFolder(target);
      }
      wchar_t buf[96];
      swprintf_s(buf, L"%d carpetas", (int)g_app.boxes.size());
      announce(buf);
      break;
    }
    case JOB_MESSAGES: {
      if (!r->ok) {
        MessageBoxW(g_app.main, (L"No se pudieron leer los mensajes.\r\n\r\n" + r->error).c_str(),
                    L"OL Producciones", MB_ICONERROR | MB_OK);
        announce(L"No se pudieron leer los mensajes.");
        break;
      }
      g_app.messages = r->messages;
      fillMessageList();
      break;
    }
    case JOB_MESSAGE: {
      if (!r->ok) {
        MessageBoxW(g_app.main, (L"No se pudo abrir el mensaje.\r\n\r\n" + r->error).c_str(),
                    L"OL Producciones", MB_ICONERROR | MB_OK);
        announce(L"No se pudo abrir el mensaje.");
        break;
      }
      g_app.current = r->full;
      showMessageBody();
      // marca como leido en el servidor
      for (auto& m : g_app.messages) {
        if (m.uid == r->uid && !m.seen) {
          m.seen = true;
          Job job;
          job.kind = JOB_SEEN;
          job.accountIndex = g_app.accountIndex;
          job.folder = g_app.folder;
          job.uid = m.uid;
          job.seenValue = true;
          launchJob(job);
          fillMessageList();
          break;
        }
      }
      announce(L"Mensaje abierto.");
      SetFocus(g_app.body);
      break;
    }
    case JOB_SEEN:
    case JOB_DELETE: {
      if (!r->ok) {
        MessageBoxW(g_app.main, (L"No se pudo actualizar el mensaje.\r\n\r\n" + r->error).c_str(),
                    L"OL Producciones", MB_ICONWARNING | MB_OK);
      }
      if (r->kind == JOB_DELETE && r->ok) {
        refreshMessages();
        announce(L"Mensaje eliminado.");
      }
      break;
    }
    case JOB_SEND: {
      if (r->ok) {
        MessageBoxW(g_app.main, L"El mensaje se envió.", L"OL Producciones - Correo",
                    MB_ICONINFORMATION | MB_OK);
        announce(L"Mensaje enviado.");
      } else {
        MessageBoxW(g_app.main, (L"No se pudo enviar el mensaje.\r\n\r\n" + r->error).c_str(),
                    L"OL Producciones", MB_ICONERROR | MB_OK);
        announce(L"No se pudo enviar el mensaje.");
      }
      break;
    }
    case JOB_DRAFT: {
      if (r->ok) {
        MessageBoxW(g_app.main, L"El borrador se guardo en el servidor.", L"OL Producciones - Correo",
                    MB_ICONINFORMATION | MB_OK);
        announce(L"Borrador guardado.");
      } else {
        MessageBoxW(g_app.main, (L"No se pudo guardar el borrador.\r\n\r\n" + r->error).c_str(),
                    L"OL Producciones", MB_ICONERROR | MB_OK);
      }
      break;
    }
    case JOB_SEARCH: {
      if (!r->ok) {
        MessageBoxW(g_app.main, (L"La búsqueda fallo.\r\n\r\n" + r->error).c_str(),
                    L"OL Producciones", MB_ICONERROR | MB_OK);
        break;
      }
      g_app.messages = r->messages;
      fillMessageList();
      wchar_t buf[128];
      swprintf_s(buf, L"%d resultados", (int)g_app.messages.size());
      announce(buf);
      break;
    }
    case JOB_ATTACHMENT: {
      if (r->ok) {
        std::wstring msg = L"Adjunto guardado en:\r\n" + widen(r->savedPath);
        MessageBoxW(g_app.main, msg.c_str(), L"OL Producciones", MB_ICONINFORMATION | MB_OK);
      } else {
        MessageBoxW(g_app.main, (L"No se pudo guardar el adjunto.\r\n\r\n" + r->error).c_str(),
                    L"OL Producciones", MB_ICONERROR | MB_OK);
      }
      break;
    }
    default:
      break;
  }
  delete r;
}

static void handleMenu(int id) {
  switch (id) {
    case IDM_FILE_ACCOUNTS: {
      if (showAccountsDialog(g_app.main, g_app.cfg)) {
        std::string err;
        saveConfig(g_app.cfg, err);
        populateTree();
        if (!g_app.cfg.accounts.empty()) refreshFolders(0);
      }
      break;
    }
    case IDM_FILE_EXIT:
      PostMessageW(g_app.main, WM_CLOSE, 0, 0);
      break;
    case IDM_MAIL_NEW: {
      if (g_app.cfg.accounts.empty()) {
        MessageBoxW(g_app.main, L"Primero agregue una cuenta de correo.", L"OL Producciones - Correo",
                    MB_ICONINFORMATION | MB_OK);
        break;
      }
      openCompose(g_app.cfg.accounts[(size_t)g_app.accountIndex], nullptr, false);
      break;
    }
    case IDM_MAIL_REPLY: {
      int idx = selectedMessageIndex();
      if (idx < 0) {
        announce(L"Seleccione un mensaje para responder.");
        break;
      }
      openCompose(g_app.cfg.accounts[(size_t)g_app.accountIndex], &g_app.messages[(size_t)idx], false);
      break;
    }
    case IDM_MAIL_FORWARD: {
      int idx = selectedMessageIndex();
      if (idx < 0) {
        announce(L"Seleccione un mensaje para reenviar.");
        break;
      }
      openCompose(g_app.cfg.accounts[(size_t)g_app.accountIndex], &g_app.messages[(size_t)idx], true);
      break;
    }
    case IDM_MAIL_MARK_READ:
    case IDM_MAIL_MARK_UNREAD: {
      int idx = selectedMessageIndex();
      if (idx < 0) break;
      Job job;
      job.kind = JOB_SEEN;
      job.accountIndex = g_app.accountIndex;
      job.folder = g_app.folder;
      job.uid = g_app.messages[(size_t)idx].uid;
      job.seenValue = (id == IDM_MAIL_MARK_READ);
      launchJob(job);
      g_app.messages[(size_t)idx].seen = job.seenValue;
      fillMessageList();
      break;
    }
    case IDM_MAIL_DELETE: {
      int idx = selectedMessageIndex();
      if (idx < 0) break;
      if (MessageBoxW(g_app.main, L"Eliminar el mensaje seleccionado?", L"OL Producciones - Correo",
                      MB_ICONQUESTION | MB_YESNO) != IDYES)
        break;
      Job job;
      job.kind = JOB_DELETE;
      job.accountIndex = g_app.accountIndex;
      job.folder = g_app.folder;
      job.uid = g_app.messages[(size_t)idx].uid;
      setBusy(true, L"Eliminando el mensaje...");
      launchJob(job);
      break;
    }
    case IDM_MAIL_REFRESH:
      refreshMessages();
      break;
    case IDM_MAIL_SEARCH: {
      SearchQuery q;
      std::string folder = g_app.folder;
      if (!showSearchDialog(g_app.main, q, folder)) break;
      g_app.folder = folder;
      Job job;
      job.kind = JOB_SEARCH;
      job.accountIndex = g_app.accountIndex;
      job.folder = folder;
      job.query = q;
      setBusy(true, L"Buscando...");
      launchJob(job);
      break;
    }
    case IDM_MAIL_ATTACH:
      showAttachmentsDialog(g_app.main);
      break;
    case IDM_VIEW_FOLDERS:
      SetFocus(g_app.tree);
      announce(L"Carpetas");
      break;
    case IDM_VIEW_LIST:
      SetFocus(g_app.list);
      announce(L"Lista de mensajes");
      break;
    case IDM_VIEW_BODY:
      SetFocus(g_app.body);
      announce(L"Lectura del mensaje");
      break;
    case IDM_HELP_KEYS:
      showKeysDialog(g_app.main);
      break;
    case IDM_HELP_UPDATE:
      iniciarComprobacionActualizacion(true);
      break;
    case IDM_HELP_ABOUT:
      showAboutDialog(g_app.main);
      break;
    default:
      break;
  }
}

static LRESULT CALLBACK mainProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_CREATE: {
      g_app.main = hwnd;
      g_app.hinst = (HINSTANCE)GetWindowLongPtrW(hwnd, GWLP_HINSTANCE);
      SetTimer(hwnd, 1, 4000, nullptr);
      CreateWindowExW(WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"Carpetas",
                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | TVS_HASBUTTONS | TVS_HASLINES |
                          TVS_LINESATROOT | TVS_SHOWSELALWAYS,
                      0, 0, 100, 100, hwnd, (HMENU)IDC_TREE_FOLDERS, g_app.hinst, nullptr);
      g_app.tree = GetDlgItem(hwnd, IDC_TREE_FOLDERS);
      CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"Mensajes",
                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS,
                      0, 0, 100, 100, hwnd, (HMENU)IDC_LIST_MESSAGES, g_app.hinst, nullptr);
      g_app.list = GetDlgItem(hwnd, IDC_LIST_MESSAGES);
      ListView_SetExtendedListViewStyle(g_app.list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
      s_bodyLabel = CreateWindowExW(0, L"STATIC", L"Lectura del mensaje:", WS_CHILD | WS_VISIBLE,
                                   0, 0, 10, 10, hwnd, (HMENU)kIdBodyLabel, g_app.hinst, nullptr);
      CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_READONLY | WS_VSCROLL |
                          ES_AUTOVSCROLL,
                      0, 0, 100, 100, hwnd, (HMENU)IDC_EDIT_BODY, g_app.hinst, nullptr);
      g_app.body = GetDlgItem(hwnd, IDC_EDIT_BODY);
      g_app.status = CreateStatusWindowW(WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP, L"Listo", hwnd,
                                         IDC_STATUSBAR);
      int parts[3] = {320, 470, -1};
      SendMessageW(g_app.status, SB_SETPARTS, 3, (LPARAM)parts);

      NONCLIENTMETRICSW ncm;
      ZeroMemory(&ncm, sizeof ncm);
      ncm.cbSize = sizeof ncm;
      if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0)) {
        g_app.font = CreateFontIndirectW(&ncm.lfMessageFont);
        HWND controls[3] = {g_app.tree, g_app.list, g_app.body};
        for (HWND c : controls)
          if (c) SendMessageW(c, WM_SETFONT, (WPARAM)g_app.font, TRUE);
      }
      LVCOLUMNW col;
      ZeroMemory(&col, sizeof col);
      col.mask = LVCF_TEXT | LVCF_WIDTH;
      col.pszText = const_cast<wchar_t*>(L"De");
      col.cx = 190;
      ListView_InsertColumn(g_app.list, 0, &col);
      col.pszText = const_cast<wchar_t*>(L"Asunto");
      col.cx = 430;
      ListView_InsertColumn(g_app.list, 1, &col);
      col.pszText = const_cast<wchar_t*>(L"Fecha");
      col.cx = 130;
      ListView_InsertColumn(g_app.list, 2, &col);
      col.pszText = const_cast<wchar_t*>(L"Estado");
      col.cx = 90;
      ListView_InsertColumn(g_app.list, 3, &col);

      HMENU menu = LoadMenuW(g_app.hinst, MAKEINTRESOURCEW(IDR_MAINMENU));
      if (menu) SetMenu(hwnd, menu);

      std::string err;
      if (!g_demoMode) loadConfig(g_app.cfg, err);
      populateTree();
      if (g_demoMode) return 0;
      if (!g_app.cfg.accounts.empty()) {
        PostMessageW(hwnd, WM_COMMAND, MAKEWPARAM(IDM_MAIL_REFRESH_STARTUP, 0), 0);
      } else {
        PostMessageW(hwnd, WM_APP + 12, 0, 0);
      }
      return 0;
    }
    case WM_APP + 12: {
      if (showAccountsDialog(hwnd, g_app.cfg)) {
        std::string err;
        saveConfig(g_app.cfg, err);
        populateTree();
        if (!g_app.cfg.accounts.empty()) refreshFolders(0);
      }
      return 0;
    }
    case IDM_MAIL_REFRESH_STARTUP: {
      refreshFolders(0);
      return 0;
    }
    case WM_SIZE:
      layoutChildren(hwnd);
      return 0;
    case WM_GETMINMAXINFO: {
      MINMAXINFO* mmi = (MINMAXINFO*)lParam;
      mmi->ptMinTrackSize.x = 640;
      mmi->ptMinTrackSize.y = 420;
      return 0;
    }
    case WM_COMMAND: {
      int id = LOWORD(wParam);
      if (id == IDM_MAIL_REFRESH_STARTUP) return 0;
      handleMenu(id);
      return 0;
    }
    case WM_APP_JOB_DONE:
      applyJobResult((JobResult*)lParam);
      return 0;
    case WM_APP_UPDATE_DONE:
      aplicarResultadoActualizacion((UpdateUiResult*)lParam);
      return 0;
    case WM_TIMER:
      if (wParam == 1) {
        KillTimer(hwnd, 1);
        comprobarActualizacionAlArrancar();
        return 0;
      }
      break;
    case WM_NOTIFY: {
      NMHDR* hdr = (NMHDR*)lParam;
      if (hdr->idFrom == IDC_TREE_FOLDERS && hdr->code == TVN_SELCHANGEDW) {
        NMTREEVIEWW* tv = (NMTREEVIEWW*)lParam;
        LPARAM data = tv->itemNew.lParam;
        if (data >= kNodeFolder) {
          g_app.accountIndex = (int)(data - kNodeFolder);
          wchar_t buf[512] = {0};
          TVITEMW item;
          ZeroMemory(&item, sizeof item);
          item.mask = TVIF_TEXT;
          item.hItem = tv->itemNew.hItem;
          item.pszText = buf;
          item.cchTextMax = 511;
          SendMessageW(g_app.tree, TVM_GETITEMW, 0, (LPARAM)&item);
          std::wstring name = buf;
          size_t paren = name.find(L" (");
          if (paren != std::wstring::npos) name = name.substr(0, paren);
          g_app.folder = narrow(name);
          refreshMessages();
        } else if (data >= kNodeAccount) {
          g_app.accountIndex = (int)(data - kNodeAccount);
          if (g_app.boxes.empty()) refreshFolders(g_app.accountIndex);
        }
        return 0;
      }
      if (hdr->idFrom == IDC_LIST_MESSAGES) {
        if (hdr->code == NM_DBLCLK || hdr->code == LVN_ITEMACTIVATE) {
          openSelectedMessage();
          return 0;
        }
        if (hdr->code == LVN_KEYDOWN) {
          NMLVKEYDOWN* kd = (NMLVKEYDOWN*)lParam;
          if (kd->wVKey == VK_RETURN) {
            openSelectedMessage();
            return 0;
          }
        }
      }
      return 0;
    }
    case WM_CLOSE:
      DestroyWindow(hwnd);
      return 0;
    case WM_DESTROY:
      if (g_app.font) DeleteObject(g_app.font);
      g_app.font = nullptr;
      g_app.main = nullptr;
      PostQuitMessage(0);
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void fillDemoData() {
  Account a = Account::newForEmail("contacto@olproducciones.com");
  a.name = "OL Producciones";
  a.password.clear();
  g_app.cfg.accounts.clear();
  g_app.cfg.accounts.push_back(a);
  populateTree();
  HTREEITEM node = findAccountNode(0);
  if (node) {
    MailboxInfo inbox;
    inbox.name = "INBOX";
    inbox.unseen = 2;
    MailboxInfo sent;
    sent.name = "Sent";
    MailboxInfo drafts;
    drafts.name = "Drafts";
    MailboxInfo trash;
    trash.name = "Trash";
    g_app.boxes = {inbox, sent, drafts, trash};
    addFolderNodes(node, 0, g_app.boxes);
    SendMessageW(g_app.tree, TVM_EXPAND, TVE_EXPAND, (LPARAM)node);
    selectFolder("INBOX");
  }
  g_app.folder = "INBOX";
  g_app.messages.clear();
  const char* subjects[3] = {"Bienvenida a OL Producciones", "Programación de la semana",
                             "Prueba con adjunto"};
  const char* senders[3] = {"Ruben Lopez", "Corazon Apasionado", "Programas"};
  for (int i = 0; i < 3; i++) {
    MessageSummary m;
    m.uid = (uint32_t)(101 + i);
    m.seq = (uint32_t)(i + 1);
    m.subject = subjects[i];
    m.fromName = senders[i];
    m.fromAddr = i == 0 ? "contacto@olproducciones.com" : "programas@olproducciones.com";
    m.date = (std::time_t)(1765000000 + i * 3600);
    m.size = 2400 + i * 900;
    m.seen = i > 0;
    m.hasAttachments = (i == 2);
    m.toText = "contacto@olproducciones.com";
    g_app.messages.push_back(m);
  }
  fillMessageList();
  FullMessage full;
  full.info = g_app.messages[0];
  full.bodyText =
      "Hola Ana, esta es la ventana del gestor de correo.\n\n"
      "Arriba a la izquierda están las carpetas; a la derecha, la lista de mensajes, y abajo el "
      "texto del mensaje. Se maneja con Tab, las flechas y Enter, y el lector de pantalla lee todo.";
  g_app.current = full;
  showMessageBody();
  updateCounts();
  announce(L"Demostración de la ventana");
}

bool createMainWindow(HINSTANCE hinst, int nCmdShow) {
  g_app.hinst = hinst;
  WNDCLASSEXW wc;
  ZeroMemory(&wc, sizeof wc);
  wc.cbSize = sizeof wc;
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = mainProc;
  wc.hInstance = hinst;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
  wc.lpszClassName = kMainClass;
  wc.hIcon = LoadIconW(hinst, MAKEINTRESOURCEW(IDI_APPICON));
  if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;

  HWND hwnd = CreateWindowExW(0, kMainClass, L"OL Producciones",
                              WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 1100,
                              720, nullptr, nullptr, hinst, nullptr);
  if (!hwnd) return false;
  layoutChildren(hwnd);
  if (g_demoMode) fillDemoData();
  if (nCmdShow != SW_HIDE) {
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);
  } else {
    // en modo de prueba se fuerza el acomodo sin mostrar la ventana
    layoutChildren(hwnd);
  }
  if (g_dialogoPruebaActualizacion) {
    mostrarDialogoActualizacion(widen(CORREO_VERSION).c_str(),
                                L"Corrección de errores y mejoras de accesibilidad.", true, true);
  }
  HACCEL accel = LoadAcceleratorsW(hinst, MAKEINTRESOURCEW(IDR_ACCEL));
  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    HWND compose = composeWindow();
    if (compose && IsDialogMessageW(compose, &msg)) continue;
    HWND upd = ventanaActualizacion();
    if (upd && IsDialogMessageW(upd, &msg)) continue;
    if (!TranslateAcceleratorW(hwnd, accel, &msg)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
  return true;
}

}  // namespace ui
}  // namespace correo
