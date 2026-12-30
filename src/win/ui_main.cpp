#include "winpre.h"
#include <windows.h>
#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <cctype>
#include <ctime>
#include <map>
#include <string>
#include <utility>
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

// Carpetas: el nombre que manda el servidor se guarda aparte del texto que se ve.
static std::map<HTREEITEM, std::pair<int, std::string>> s_folderNodes;
// Mensajes ya bajados, para que moverse con las flechas no golpee el servidor.
static std::map<std::string, FullMessage> s_bodyCache;
// Mientras se rellena la lista no se dispara la vista previa.
static bool s_suppressPreview = false;

std::wstring widen(const std::string& s) { return utf8ToWide(s); }
std::string narrow(const std::wstring& w) { return wideToUtf8(w); }

static const int kBarraAlto = 32;
static const int kBarraIds[6] = {IDM_MAIL_OPEN, IDM_MAIL_NEW, IDM_MAIL_REPLY, IDM_MAIL_FORWARD,
                                 IDM_MAIL_DELETE, IDM_MAIL_REFRESH};
static const wchar_t* kBarraTextos[6] = {L"Abrir", L"Nuevo", L"Responder", L"Reenviar", L"Eliminar",
                                         L"Actualizar"};
static const int kBarraAnchos[6] = {70, 80, 100, 90, 90, 100};

static int toolbarHeight() { return g_app.toolbar ? kBarraAlto : 0; }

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
  int barH = toolbarHeight();
  if (barH > 0) {
    int bx = 8;
    for (int i = 0; i < 6; i++) {
      if (!g_app.botones[i]) continue;
      MoveWindow(g_app.botones[i], bx, 4, kBarraAnchos[i], 24, TRUE);
      bx += kBarraAnchos[i] + 6;
    }
  }
  int height = rc.bottom - statusH - barH;
  if (height < 0) height = 0;
  int treeW = 270;
  if (width < 700) treeW = 200;
  // Sin panel de vista previa: la lista ocupa todo el alto disponible.
  int listH = height;
  if (listH < 120) listH = 120;
  if (g_app.tree) MoveWindow(g_app.tree, 0, barH, treeW, height, TRUE);
  if (g_app.list) MoveWindow(g_app.list, treeW, barH, width - treeW, listH, TRUE);
  if (g_app.status) MoveWindow(g_app.status, 0, rc.bottom - statusH, width, statusH, TRUE);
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

// Nombre que se ve en el arbol para una carpeta del servidor.
static std::wstring folderDisplayName(const std::string& raw) {
  std::string up;
  for (char c : raw) up.push_back((char)toupper((unsigned char)c));
  if (up == "INBOX") return L"Bandeja de entrada";
  if (up == "SENT" || up == "SENT ITEMS" || up == "SENT MESSAGES" || up == "SENT MAIL")
    return L"Enviados";
  if (up == "DRAFTS" || up == "DRAFT") return L"Borradores";
  if (up == "TRASH" || up == "DELETED ITEMS" || up == "DELETED MESSAGES" || up == "BIN")
    return L"Papelera";
  if (up == "JUNK" || up == "SPAM" || up == "JUNK E-MAIL" || up == "BULK MAIL")
    return L"Correo no deseado";
  if (up == "ARCHIVE" || up == "ARCHIVES") return L"Archivados";
  return widen(raw);
}

static std::string cacheKey(int accountIndex, const std::string& folder, uint32_t uid) {
  return std::to_string(accountIndex) + "|" + folder + "|" + std::to_string(uid);
}

static void setFolder(const std::string& folder) {
  if (g_app.folder != folder) s_bodyCache.clear();
  g_app.folder = folder;
}

static int compararSinMayus(const std::string& a, const std::string& b) {
  size_t n = a.size() < b.size() ? a.size() : b.size();
  for (size_t i = 0; i < n; i++) {
    int ca = tolower((unsigned char)a[i]);
    int cb = tolower((unsigned char)b[i]);
    if (ca != cb) return ca < cb ? -1 : 1;
  }
  if (a.size() == b.size()) return 0;
  return a.size() < b.size() ? -1 : 1;
}

// Ordena la lista como en el Outlook Express clasico: por la columna elegida.
static void sortMessages() {
  int col = g_app.sortColumn;
  bool asc = g_app.sortAscending;
  std::stable_sort(g_app.messages.begin(), g_app.messages.end(),
                   [col, asc](const MessageSummary& a, const MessageSummary& b) {
                     int cmp = 0;
                     switch (col) {
                       case 0:
                         cmp = compararSinMayus(a.fromName.empty() ? a.fromAddr : a.fromName,
                                                b.fromName.empty() ? b.fromAddr : b.fromName);
                         break;
                       case 1:
                         cmp = compararSinMayus(a.subject, b.subject);
                         break;
                       case 2:
                         cmp = (a.date < b.date) ? -1 : (a.date > b.date ? 1 : 0);
                         break;
                       case 3:
                         cmp = (a.seen == b.seen) ? 0 : (a.seen ? 1 : -1);
                         break;
                       default:
                         cmp = 0;
                         break;
                     }
                     if (cmp == 0) cmp = (a.uid < b.uid) ? -1 : (a.uid > b.uid ? 1 : 0);
                     return asc ? cmp < 0 : cmp > 0;
                   });
}

static void setSortIndicator(HWND list, int col, bool asc) {
  HWND header = (HWND)SendMessageW(list, LVM_GETHEADER, 0, 0);
  if (!header) return;
  int n = Header_GetItemCount(header);
  for (int i = 0; i < n; i++) {
    HDITEMW item;
    ZeroMemory(&item, sizeof item);
    item.mask = HDI_FORMAT;
    if (!Header_GetItem(header, i, &item)) continue;
    item.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
    if (i == col) item.fmt |= (asc ? HDF_SORTUP : HDF_SORTDOWN);
    Header_SetItem(header, i, &item);
  }
}

static void updateRowState(int idx) {
  if (!g_app.list || idx < 0 || idx >= (int)g_app.messages.size()) return;
  const MessageSummary& m = g_app.messages[(size_t)idx];
  ListView_SetItemText(g_app.list, idx, 3,
                       const_cast<wchar_t*>(m.seen ? L"Leído" : L"Sin leer"));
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

// El mensaje se abre en su propia ventana, y solo cuando se pide: nada de
// vista previa en la ventana principal.
static HWND s_msgWindow = nullptr;
static HWND s_msgEdit = nullptr;

static void layoutMessageWindow() {
  if (!s_msgWindow || !s_msgEdit) return;
  RECT rc;
  GetClientRect(s_msgWindow, &rc);
  MoveWindow(s_msgEdit, 0, 0, rc.right, rc.bottom, TRUE);
}

static LRESULT CALLBACK messageEditProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                        UINT_PTR, DWORD_PTR) {
  if (msg == WM_KEYDOWN && wParam == VK_ESCAPE) {
    if (s_msgWindow) ShowWindow(s_msgWindow, SW_HIDE);
    return 0;
  }
  return DefSubclassProc(hwnd, msg, wParam, lParam);
}

static LRESULT CALLBACK messageProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_SIZE:
      layoutMessageWindow();
      return 0;
    case WM_SETFOCUS:
      if (s_msgEdit) SetFocus(s_msgEdit);
      return 0;
    case WM_CLOSE:
      ShowWindow(hwnd, SW_HIDE);
      return 0;
    case WM_DESTROY:
      s_msgWindow = nullptr;
      s_msgEdit = nullptr;
      g_app.body = nullptr;
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void ensureMessageWindow() {
  if (s_msgWindow) return;
  WNDCLASSEXW wc;
  ZeroMemory(&wc, sizeof wc);
  wc.cbSize = sizeof wc;
  wc.lpfnWndProc = messageProc;
  wc.hInstance = g_app.hinst;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
  wc.lpszClassName = L"OlProduccionesCorreoMensaje";
  RegisterClassExW(&wc);
  s_msgWindow = CreateWindowExW(WS_EX_APPWINDOW, L"OlProduccionesCorreoMensaje", L"Mensaje",
                                WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 780, 620,
                                g_app.main, nullptr, g_app.hinst, nullptr);
  if (!s_msgWindow) return;
  s_msgEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                              WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_READONLY |
                                  WS_VSCROLL | ES_AUTOVSCROLL,
                              0, 0, 100, 100, s_msgWindow, (HMENU)IDC_EDIT_BODY, g_app.hinst,
                              nullptr);
  if (s_msgEdit) {
    if (g_app.font) SendMessageW(s_msgEdit, WM_SETFONT, (WPARAM)g_app.font, TRUE);
    SetWindowSubclass(s_msgEdit, messageEditProc, 2, 0);
  }
  g_app.body = s_msgEdit;
  layoutMessageWindow();
}

static void showMessageBody() {
  ensureMessageWindow();
  if (!s_msgEdit) return;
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
  SetWindowTextW(s_msgEdit, text.c_str());
  std::wstring titulo = L"Mensaje";
  if (!m.info.subject.empty()) titulo += L": " + widen(m.info.subject);
  SetWindowTextW(s_msgWindow, titulo.c_str());
  ShowWindow(s_msgWindow, SW_SHOW);
  SetForegroundWindow(s_msgWindow);
  SendMessageW(s_msgEdit, EM_SETSEL, 0, 0);
  SendMessageW(s_msgEdit, EM_SCROLLCARET, 0, 0);
  SetFocus(s_msgEdit);
  NotifyWinEvent(EVENT_OBJECT_VALUECHANGE, s_msgEdit, OBJID_CLIENT, CHILDID_SELF);
}

static int selectedMessageIndex();

static void fillMessageList() {
  if (!g_app.list) return;
  int previo = selectedMessageIndex();
  uint32_t keep = previo >= 0 ? g_app.messages[(size_t)previo].uid : 0;
  sortMessages();
  s_suppressPreview = true;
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
  setSortIndicator(g_app.list, g_app.sortColumn, g_app.sortAscending);
  int destino = -1;
  if (keep) {
    for (size_t i = 0; i < g_app.messages.size(); i++)
      if (g_app.messages[i].uid == keep) {
        destino = (int)i;
        break;
      }
  }
  if (destino < 0 && !g_app.messages.empty()) destino = 0;
  if (destino >= 0)
    ListView_SetItemState(g_app.list, destino, LVIS_SELECTED | LVIS_FOCUSED,
                          LVIS_SELECTED | LVIS_FOCUSED);
  s_suppressPreview = false;
  wchar_t msg[128];
  swprintf_s(msg, L"%d mensajes en la lista", (int)g_app.messages.size());
  announce(msg);
  updateCounts();
}

static int selectedMessageIndex() {
  if (!g_app.list) return -1;
  int idx = ListView_GetNextItem(g_app.list, -1, LVNI_SELECTED);
  if (idx < 0 || idx >= (int)g_app.messages.size()) return -1;
  return idx;
}


// Recorrido de paneles: barra de botones, carpetas, lista y lectura.
static void movePaneFocus(HWND desde, bool atras) {
  HWND orden[4] = {g_app.toolbar, g_app.tree, g_app.list, g_app.body};
  const wchar_t* nombres[4] = {L"Barra de botones", L"Carpetas", L"Lista de mensajes",
                               L"Lectura del mensaje"};
  int actual = -1;
  for (int i = 0; i < 4; i++)
    if (orden[i] && orden[i] == desde) actual = i;
  if (actual < 0) {
    if (g_app.tree) {
      SetFocus(g_app.tree);
      announce(L"Carpetas");
    }
    return;
  }
  for (int paso = 1; paso <= 4; paso++) {
    int i = atras ? (actual - paso + 8) % 4 : (actual + paso) % 4;
    if (!orden[i]) continue;
    SetFocus(orden[i]);
    announce(nombres[i]);
    return;
  }
}

static void nextPane() { movePaneFocus(GetFocus(), false); }

static LRESULT CALLBACK paneProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                 UINT_PTR, DWORD_PTR) {
  if (msg == WM_KEYDOWN && wParam == VK_TAB) {
    movePaneFocus(hwnd, (GetKeyState(VK_SHIFT) & 0x8000) != 0);
    return 0;
  }
  return DefSubclassProc(hwnd, msg, wParam, lParam);
}

// Fila de botones, como la barra del Outlook Express clasico.
static void crearBotonera(HWND hwnd, HINSTANCE hinst) {
  int x = 8;
  for (int i = 0; i < 6; i++) {
    HWND b = CreateWindowExW(0, L"BUTTON", kBarraTextos[i],
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, x, 4,
                             kBarraAnchos[i], 24, hwnd, (HMENU)(INT_PTR)kBarraIds[i], hinst,
                             nullptr);
    g_app.botones[i] = b;
    x += kBarraAnchos[i] + 6;
  }
  g_app.toolbar = g_app.botones[0];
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
  s_bodyCache.clear();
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
  if (idx < 0) {
    announce(L"No hay ningún mensaje elegido en la lista.");
    return;
  }
  const MessageSummary& m = g_app.messages[(size_t)idx];
  // Si el cuerpo ya se bajo antes, se abre al instante y no se vuelve al servidor.
  std::string key = cacheKey(g_app.accountIndex, g_app.folder, m.uid);
  auto it = s_bodyCache.find(key);
  if (it != s_bodyCache.end()) {
    g_app.current = it->second;
    showMessageBody();
    if (!m.seen) {
      g_app.messages[(size_t)idx].seen = true;
      updateRowState(idx);
      Job visto;
      visto.kind = JOB_SEEN;
      visto.accountIndex = g_app.accountIndex;
      visto.folder = g_app.folder;
      visto.uid = m.uid;
      visto.seenValue = true;
      launchJob(visto);
    }
    return;
  }
  Job job;
  job.kind = JOB_MESSAGE;
  job.accountIndex = g_app.accountIndex;
  job.folder = g_app.folder;
  job.uid = m.uid;
  job.markSeen = true;
  setBusy(true, L"Abriendo el mensaje...");
  launchJob(job);
}

static void populateTree() {
  if (!g_app.tree) return;
  s_folderNodes.clear();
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
    std::wstring name = folderDisplayName(b.name);
    if (b.unseen) name += L" (" + std::to_wstring(b.unseen) + L" sin leer)";
    ins.item.pszText = const_cast<wchar_t*>(name.c_str());
    ins.item.lParam = kNodeFolder + (LPARAM)accountIndex;
    HTREEITEM h = (HTREEITEM)SendMessageW(g_app.tree, TVM_INSERTITEMW, 0, (LPARAM)&ins);
    if (h) s_folderNodes[h] = std::make_pair(accountIndex, b.name);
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
    auto it = s_folderNodes.find(h);
    if (it != s_folderNodes.end() && it->second.second == name) {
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
        MessageBoxW(g_app.main, msg.c_str(), L"Ol Producciones", MB_ICONERROR | MB_OK);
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
                    L"Ol Producciones", MB_ICONERROR | MB_OK);
        announce(L"No se pudieron leer los mensajes.");
        break;
      }
      g_app.messages = r->messages;
      fillMessageList();
      break;
    }
    case JOB_MESSAGE: {
      bool vistaPrevia = !r->markSeen;
      if (!r->ok) {
        if (vistaPrevia) break;
        MessageBoxW(g_app.main, (L"No se pudo abrir el mensaje.\r\n\r\n" + r->error).c_str(),
                    L"Ol Producciones", MB_ICONERROR | MB_OK);
        announce(L"No se pudo abrir el mensaje.");
        break;
      }
      int idx = selectedMessageIndex();
      if (vistaPrevia && (idx < 0 || g_app.messages[(size_t)idx].uid != r->uid)) break;
      s_bodyCache[cacheKey(g_app.accountIndex, g_app.folder, r->uid)] = r->full;
      g_app.current = r->full;
      showMessageBody();
      if (vistaPrevia) break;
      if (idx >= 0 && g_app.messages[(size_t)idx].uid == r->uid && !g_app.messages[(size_t)idx].seen) {
        g_app.messages[(size_t)idx].seen = true;
        updateRowState(idx);
        Job job;
        job.kind = JOB_SEEN;
        job.accountIndex = g_app.accountIndex;
        job.folder = g_app.folder;
        job.uid = r->uid;
        job.seenValue = true;
        launchJob(job);
      }
      announce(L"Mensaje abierto.");
      SetFocus(g_app.body);
      break;
    }
    case JOB_SEEN:
    case JOB_DELETE: {
      if (!r->ok) {
        MessageBoxW(g_app.main, (L"No se pudo actualizar el mensaje.\r\n\r\n" + r->error).c_str(),
                    L"Ol Producciones", MB_ICONWARNING | MB_OK);
      }
      if (r->kind == JOB_DELETE && r->ok) {
        refreshMessages();
        announce(L"Mensaje eliminado.");
      }
      break;
    }
    case JOB_SEND: {
      if (r->ok) {
        MessageBoxW(g_app.main, L"El mensaje se envió.", L"Ol Producciones - Correo",
                    MB_ICONINFORMATION | MB_OK);
        announce(L"Mensaje enviado.");
      } else {
        MessageBoxW(g_app.main, (L"No se pudo enviar el mensaje.\r\n\r\n" + r->error).c_str(),
                    L"Ol Producciones", MB_ICONERROR | MB_OK);
        announce(L"No se pudo enviar el mensaje.");
      }
      break;
    }
    case JOB_DRAFT: {
      if (r->ok) {
        MessageBoxW(g_app.main, L"El borrador se guardo en el servidor.", L"Ol Producciones - Correo",
                    MB_ICONINFORMATION | MB_OK);
        announce(L"Borrador guardado.");
      } else {
        MessageBoxW(g_app.main, (L"No se pudo guardar el borrador.\r\n\r\n" + r->error).c_str(),
                    L"Ol Producciones", MB_ICONERROR | MB_OK);
      }
      break;
    }
    case JOB_SEARCH: {
      if (!r->ok) {
        MessageBoxW(g_app.main, (L"La búsqueda fallo.\r\n\r\n" + r->error).c_str(),
                    L"Ol Producciones", MB_ICONERROR | MB_OK);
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
        MessageBoxW(g_app.main, msg.c_str(), L"Ol Producciones", MB_ICONINFORMATION | MB_OK);
      } else {
        MessageBoxW(g_app.main, (L"No se pudo guardar el adjunto.\r\n\r\n" + r->error).c_str(),
                    L"Ol Producciones", MB_ICONERROR | MB_OK);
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
        MessageBoxW(g_app.main, L"Primero agregue una cuenta de correo.", L"Ol Producciones - Correo",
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
      if (MessageBoxW(g_app.main, L"Eliminar el mensaje seleccionado?", L"Ol Producciones - Correo",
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
    case IDM_MAIL_OPEN:
      openSelectedMessage();
      break;
    case IDM_VIEW_NEXT_PANE:
      nextPane();
      break;
    case IDM_VIEW_LIST:
      SetFocus(g_app.list);
      announce(L"Lista de mensajes");
      break;
    case IDM_VIEW_BODY:
      if (g_app.body) {
        SetFocus(g_app.body);
        announce(L"Lectura del mensaje");
      } else {
        announce(L"No hay ningún mensaje abierto. Pulse Enter sobre un mensaje para abrirlo.");
      }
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
      // Sin panel de lectura: el mensaje se abre en su propia ventana.
      g_app.body = nullptr;
      crearBotonera(hwnd, g_app.hinst);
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
      for (int i = 0; i < 6; i++)
        if (g_app.botones[i]) SendMessageW(g_app.botones[i], WM_SETFONT, (WPARAM)g_app.font, TRUE);
      for (HWND c : {g_app.toolbar, g_app.tree, g_app.list, g_app.body})
        if (c) SetWindowSubclass(c, paneProc, 1, 0);
      for (int i = 0; i < 6; i++)
        if (g_app.botones[i]) SetWindowSubclass(g_app.botones[i], paneProc, 1, 0);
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
          auto it = s_folderNodes.find(tv->itemNew.hItem);
          if (it != s_folderNodes.end()) {
            g_app.accountIndex = it->second.first;
            setFolder(it->second.second);
          } else {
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
            setFolder(narrow(name));
          }
          refreshMessages();
        } else if (data >= kNodeAccount) {
          g_app.accountIndex = (int)(data - kNodeAccount);
          if (g_app.boxes.empty()) refreshFolders(g_app.accountIndex);
        }
        return 0;
      }
      if (hdr->idFrom == IDC_LIST_MESSAGES) {
        if (hdr->code == LVN_ITEMCHANGED) {
          NMLISTVIEW* nv = (NMLISTVIEW*)lParam;
          if ((nv->uChanged & LVIF_STATE) && (nv->uNewState & LVIS_SELECTED) &&
              !(nv->uOldState & LVIS_SELECTED) && !s_suppressPreview) {
          }
          return 0;
        }
        if (hdr->code == LVN_COLUMNCLICK) {
          NMLISTVIEW* nv = (NMLISTVIEW*)lParam;
          int col = nv->iSubItem;
          if (col < 0 || col > 3) return 0;
          if (col == g_app.sortColumn)
            g_app.sortAscending = !g_app.sortAscending;
          else {
            g_app.sortColumn = col;
            g_app.sortAscending = (col != 2);
          }
          fillMessageList();
              const wchar_t* nombres[4] = {L"remitente", L"asunto", L"fecha", L"estado"};
          wchar_t aviso[128];
          swprintf_s(aviso, L"Ordenado por %s, %s", nombres[col],
                     g_app.sortAscending ? L"ascendente" : L"descendente");
          announce(aviso);
          return 0;
        }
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
  a.name = "Ol Producciones";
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
  const char* subjects[3] = {"Bienvenida a Ol Producciones", "Programación de la semana",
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
  const char* cuerpos[3] = {
      "Hola Ana, esta es la ventana del gestor de correo.\n\n"
      "Arriba a la izquierda están las carpetas y a la derecha la lista de mensajes. Al moverse "
      "por la lista no se abre nada: el mensaje se abre con Enter, en su propia ventana. Se "
      "maneja con Tab, las flechas y Enter, y el lector de pantalla lee todo.",
      "Hola Ana: esta es la programación de la semana, con los horarios de los programas y las "
      "repetidoras.",
      "Hola Ana: te mando el archivo de prueba adjunto para que veas cómo se guarda."};
  s_bodyCache.clear();
  for (int i = 0; i < 3; i++) {
    FullMessage f;
    f.info = g_app.messages[(size_t)i];
    f.bodyText = cuerpos[i];
    s_bodyCache[cacheKey(0, "INBOX", g_app.messages[(size_t)i].uid)] = f;
  }
  fillMessageList();
  // Al arrancar no se abre ningun mensaje: solo se llena la lista.
  g_app.current = s_bodyCache[cacheKey(0, "INBOX", g_app.messages[0].uid)];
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

  HWND hwnd = CreateWindowExW(0, kMainClass, L"Ol Producciones",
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
