#include "winpre.h"
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>

#include <cstdio>
#include <string>
#include <vector>

#include "resource.h"
#include "ui.h"
#include "util.h"

namespace correo {
namespace ui {

namespace {

const wchar_t* kComposeClass = L"OLProduccionesCorreoCompose";

struct ComposeState {
  HWND hwnd = nullptr;
  HWND to = nullptr;
  HWND cc = nullptr;
  HWND subject = nullptr;
  HWND body = nullptr;
  HWND attList = nullptr;
  Account account;
  OutgoingMessage msg;
};

ComposeState* g_compose = nullptr;

bool readFileBytes(const std::wstring& path, std::string& out) {
  FILE* f = _wfopen(path.c_str(), L"rb");
  if (!f) return false;
  out.clear();
  char buf[8192];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
  fclose(f);
  return true;
}

void refreshAttachmentList(ComposeState* st) {
  if (!st->attList) return;
  SendMessageW(st->attList, LB_RESETCONTENT, 0, 0);
  for (const auto& a : st->msg.attachments) {
    std::wstring line =
        widen(a.filename) + L" (" + widen(fileSizeText((uint32_t)a.data.size())) + L")";
    SendMessageW(st->attList, LB_ADDSTRING, 0, (LPARAM)line.c_str());
  }
}

void collectFields(ComposeState* st) {
  wchar_t buf[2048];
  GetWindowTextW(st->to, buf, 2048);
  st->msg.to = narrow(buf);
  GetWindowTextW(st->cc, buf, 2048);
  st->msg.cc = narrow(buf);
  GetWindowTextW(st->subject, buf, 2048);
  st->msg.subject = narrow(buf);
  int len = GetWindowTextLengthW(st->body);
  std::wstring text((size_t)len + 1, L'\0');
  GetWindowTextW(st->body, &text[0], len + 1);
  text.resize((size_t)len);
  st->msg.bodyText = narrow(text);
}

void doSend(ComposeState* st) {
  collectFields(st);
  if (trim(st->msg.to).empty()) {
    MessageBoxW(st->hwnd, L"Escriba la dirección del destinatario en el campo Para.",
                L"OL Producciones", MB_ICONWARNING | MB_OK);
    SetFocus(st->to);
    return;
  }
  Job job;
  job.kind = JOB_SEND;
  for (size_t i = 0; i < g_app.cfg.accounts.size(); i++)
    if (g_app.cfg.accounts[i].email == st->account.email) job.accountIndex = (int)i;
  job.message = st->msg;
  setBusy(true, L"Enviando el mensaje...");
  launchJob(job);
  DestroyWindow(st->hwnd);
}

void doSaveDraft(ComposeState* st) {
  collectFields(st);
  Job job;
  job.kind = JOB_DRAFT;
  for (size_t i = 0; i < g_app.cfg.accounts.size(); i++)
    if (g_app.cfg.accounts[i].email == st->account.email) job.accountIndex = (int)i;
  job.message = st->msg;
  setBusy(true, L"Guardando el borrador...");
  launchJob(job);
  DestroyWindow(st->hwnd);
}

void doAttach(ComposeState* st) {
  wchar_t file[1024] = {0};
  OPENFILENAMEW ofn;
  ZeroMemory(&ofn, sizeof ofn);
  ofn.lStructSize = sizeof ofn;
  ofn.hwndOwner = st->hwnd;
  ofn.lpstrFile = file;
  ofn.nMaxFile = 1024;
  ofn.lpstrFilter = L"Todos los archivos\0*.*\0";
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
  ofn.lpstrTitle = L"Elegir el archivo que se adjunta";
  if (!GetOpenFileNameW(&ofn)) return;
  std::string data;
  if (!readFileBytes(file, data)) {
    MessageBoxW(st->hwnd, L"No se pudo leer el archivo.", L"OL Producciones - Correo",
                MB_ICONERROR | MB_OK);
    return;
  }
  OutgoingAttachment a;
  std::wstring path = file;
  size_t slash = path.find_last_of(L"\\/");
  a.filename = narrow(slash == std::wstring::npos ? path : path.substr(slash + 1));
  a.contentType = "application/octet-stream";
  if (iEndsWith(a.filename, ".txt")) a.contentType = "text/plain; charset=UTF-8";
  else if (iEndsWith(a.filename, ".pdf")) a.contentType = "application/pdf";
  else if (iEndsWith(a.filename, ".jpg") || iEndsWith(a.filename, ".jpeg")) a.contentType = "image/jpeg";
  else if (iEndsWith(a.filename, ".png")) a.contentType = "image/png";
  else if (iEndsWith(a.filename, ".mp3")) a.contentType = "audio/mpeg";
  a.data = data;
  st->msg.attachments.push_back(a);
  refreshAttachmentList(st);
  std::wstring note = L"Adjuntado: " + widen(a.filename);
  announce(note.c_str());
}

LRESULT CALLBACK composeProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  ComposeState* st = (ComposeState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
  switch (msg) {
    case WM_CREATE: {
      CREATESTRUCTW* cs = (CREATESTRUCTW*)lParam;
      st = (ComposeState*)cs->lpCreateParams;
      st->hwnd = hwnd;
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
      HINSTANCE hinst = g_app.hinst;
      int y = 12;
      const wchar_t* labels[3] = {L"&Para:", L"&CC:", L"&Asunto:"};
      int ids[3] = {IDC_COMPOSE_TO, IDC_COMPOSE_CC, IDC_COMPOSE_SUBJECT};
      HWND* targets[3] = {&st->to, &st->cc, &st->subject};
      for (int i = 0; i < 3; i++) {
        CreateWindowExW(0, L"STATIC", labels[i], WS_CHILD | WS_VISIBLE, 12, y + 4, 90, 20, hwnd,
                        nullptr, hinst, nullptr);
        HWND edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 108, y, 560,
                                    24, hwnd, (HMENU)(INT_PTR)ids[i], hinst, nullptr);
        *targets[i] = edit;
        y += 32;
      }
      CreateWindowExW(0, L"STATIC", L"&Mensaje:", WS_CHILD | WS_VISIBLE, 12, y + 4, 90, 20, hwnd,
                      nullptr, hinst, nullptr);
      st->body = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_WANTRETURN |
                                     WS_VSCROLL | ES_AUTOVSCROLL,
                                 108, y, 560, 220, hwnd, (HMENU)IDC_COMPOSE_BODY, hinst, nullptr);
      y += 228;
      CreateWindowExW(0, L"STATIC", L"Adjuntos:", WS_CHILD | WS_VISIBLE, 12, y + 4, 90, 20, hwnd,
                      nullptr, hinst, nullptr);
      st->attList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOINTEGRALHEIGHT,
                                    108, y, 560, 70, hwnd, (HMENU)IDC_COMPOSE_ATT_LIST, hinst, nullptr);
      y += 78;
      CreateWindowExW(0, L"BUTTON", L"&Enviar", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                      108, y, 110, 30, hwnd, (HMENU)IDC_COMPOSE_SEND, hinst, nullptr);
      CreateWindowExW(0, L"BUTTON", L"A&djuntar...", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 228, y, 110,
                      30, hwnd, (HMENU)IDC_COMPOSE_ATTACH, hinst, nullptr);
      CreateWindowExW(0, L"BUTTON", L"Guardar &borrador", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 348, y,
                      130, 30, hwnd, (HMENU)IDC_COMPOSE_DRAFT, hinst, nullptr);
      CreateWindowExW(0, L"BUTTON", L"&Cancelar", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 488, y, 100, 30,
                      hwnd, (HMENU)IDCANCEL, hinst, nullptr);
      if (g_app.font) {
        HWND child = GetWindow(hwnd, GW_CHILD);
        while (child) {
          SendMessageW(child, WM_SETFONT, (WPARAM)g_app.font, TRUE);
          child = GetWindow(child, GW_HWNDNEXT);
        }
      }
      SetWindowTextW(st->to, widen(st->msg.to).c_str());
      SetWindowTextW(st->cc, widen(st->msg.cc).c_str());
      SetWindowTextW(st->subject, widen(st->msg.subject).c_str());
      SetWindowTextW(st->body, widen(st->msg.bodyText).c_str());
      refreshAttachmentList(st);
      SetFocus(st->to);
      return 0;
    }
    case WM_COMMAND: {
      if (!st) break;
      int id = LOWORD(wParam);
      if (id == IDC_COMPOSE_SEND) { doSend(st); return 0; }
      if (id == IDC_COMPOSE_DRAFT) { doSaveDraft(st); return 0; }
      if (id == IDC_COMPOSE_ATTACH) { doAttach(st); return 0; }
      if (id == IDCANCEL || id == IDC_COMPOSE_CANCEL) { DestroyWindow(hwnd); return 0; }
      return 0;
    }
    case WM_CLOSE:
      DestroyWindow(hwnd);
      return 0;
    case WM_DESTROY:
      if (g_compose == st) g_compose = nullptr;
      delete st;
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

HWND composeWindow() { return g_compose ? g_compose->hwnd : nullptr; }

void openComposeWith(const Account& acct, const OutgoingMessage& msg) {
  if (!g_app.hinst) return;
  static bool registered = false;
  if (!registered) {
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = composeProc;
    wc.hInstance = g_app.hinst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = kComposeClass;
    RegisterClassExW(&wc);
    registered = true;
  }
  ComposeState* st = new ComposeState();
  st->account = acct;
  st->msg = msg;
  if (st->msg.fromAddr.empty()) st->msg.fromAddr = acct.email;
  if (st->msg.fromName.empty()) st->msg.fromName = acct.name;
  g_compose = st;
  HWND hwnd = CreateWindowExW(
      WS_EX_CONTROLPARENT, kComposeClass, L"OL Producciones - Mensaje nuevo",
      WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 720, 560, g_app.main,
      nullptr, g_app.hinst, st);
  if (!hwnd) {
    g_compose = nullptr;
    delete st;
    return;
  }
  ShowWindow(hwnd, SW_SHOW);
  UpdateWindow(hwnd);
  announce(L"Ventana de mensaje nuevo.");
}

void openCompose(const Account& acct, const MessageSummary* original, bool forward) {
  OutgoingMessage msg;
  msg.fromAddr = acct.email;
  msg.fromName = acct.name;
  if (original) {
    if (forward) {
      msg.subject = "Rv: " + original->subject;
      msg.bodyText = "\r\n\r\n---------- Mensaje reenviado ----------\r\nDe: " + original->fromAddr +
                     "\r\nAsunto: " + original->subject + "\r\nFecha: " +
                     formatDateLocal(original->date, true) + "\r\n\r\n";
    } else {
      msg.subject = original->subject.rfind("Re:", 0) == 0 ? original->subject
                                                           : "Re: " + original->subject;
      msg.to = original->fromAddr;
      msg.bodyText = "\r\n\r\nEl " + formatDateLocal(original->date, true) + ", " +
                     original->fromAddr + " escribio:\r\n";
    }
  }
  openComposeWith(acct, msg);
}

}  // namespace ui
}  // namespace correo
