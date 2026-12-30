#include "winpre.h"
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>

#include <string>
#include <vector>

#include "oauth_win.h"
#include "resource.h"
#include "ui.h"
#include "util.h"

// Datos del cliente de Google. Se pasan al compilar (nunca quedan en el
// repositorio ni en un archivo de texto); si no estan, el boton lo avisa.
#ifndef CORREO_GOOGLE_CLIENT_ID
#define CORREO_GOOGLE_CLIENT_ID ""
#endif
#ifndef CORREO_GOOGLE_CLIENT_SECRET
#define CORREO_GOOGLE_CLIENT_SECRET ""
#endif

namespace correo {
namespace ui {

namespace {

struct AccountsState {
  AppConfig* cfg = nullptr;
  int index = 0;
};

std::wstring getText(HWND dlg, int id) {
  wchar_t buf[2048] = {0};
  GetDlgItemTextW(dlg, id, buf, 2048);
  return buf;
}

void setText(HWND dlg, int id, const std::wstring& text) {
  SetDlgItemTextW(dlg, id, text.c_str());
}

int getInt(HWND dlg, int id, int fallback) {
  std::wstring t = getText(dlg, id);
  if (t.empty()) return fallback;
  return _wtoi(t.c_str());
}

void fillCombo(HWND dlg, AccountsState* st) {
  HWND combo = GetDlgItem(dlg, IDC_ACC_COMBO);
  SendMessageW(combo, CB_RESETCONTENT, 0, 0);
  for (size_t i = 0; i < st->cfg->accounts.size(); i++) {
    const Account& a = st->cfg->accounts[i];
    std::wstring label = widen(a.name.empty() ? a.email : a.name);
    if (label.find(widen(a.email)) == std::wstring::npos)
      label += L" (" + widen(a.email) + L")";
    SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)label.c_str());
  }
  if (st->index >= 0 && st->index < (int)st->cfg->accounts.size())
    SendMessageW(combo, CB_SETCURSEL, st->index, 0);
}

void loadAccount(HWND dlg, AccountsState* st) {
  if (st->index < 0 || st->index >= (int)st->cfg->accounts.size()) return;
  const Account& a = st->cfg->accounts[(size_t)st->index];
  setText(dlg, IDC_ACC_NAME, widen(a.name));
  setText(dlg, IDC_ACC_EMAIL, widen(a.email));
  setText(dlg, IDC_ACC_IMAP_HOST, widen(a.imapHost));
  setText(dlg, IDC_ACC_IMAP_PORT, std::to_wstring(a.imapPort));
  CheckDlgButton(dlg, IDC_ACC_IMAP_TLS, a.imapTls ? BST_CHECKED : BST_UNCHECKED);
  setText(dlg, IDC_ACC_SMTP_HOST, widen(a.smtpHost));
  setText(dlg, IDC_ACC_SMTP_PORT, std::to_wstring(a.smtpPort));
  CheckDlgButton(dlg, IDC_ACC_SMTP_TLS, a.smtpTls ? BST_CHECKED : BST_UNCHECKED);
  CheckDlgButton(dlg, IDC_ACC_SMTP_STARTTLS, a.smtpStartTls ? BST_CHECKED : BST_UNCHECKED);
  setText(dlg, IDC_ACC_USER, widen(a.user));
  setText(dlg, IDC_ACC_PASS, widen(a.password));
}

Account readAccount(HWND dlg, const Account* previous) {
  Account a = previous ? *previous : Account();
  a.name = narrow(getText(dlg, IDC_ACC_NAME));
  a.email = narrow(getText(dlg, IDC_ACC_EMAIL));
  a.imapHost = narrow(getText(dlg, IDC_ACC_IMAP_HOST));
  a.imapPort = getInt(dlg, IDC_ACC_IMAP_PORT, 993);
  a.imapTls = IsDlgButtonChecked(dlg, IDC_ACC_IMAP_TLS) == BST_CHECKED;
  a.smtpHost = narrow(getText(dlg, IDC_ACC_SMTP_HOST));
  a.smtpPort = getInt(dlg, IDC_ACC_SMTP_PORT, 465);
  a.smtpTls = IsDlgButtonChecked(dlg, IDC_ACC_SMTP_TLS) == BST_CHECKED;
  a.smtpStartTls = IsDlgButtonChecked(dlg, IDC_ACC_SMTP_STARTTLS) == BST_CHECKED;
  a.user = narrow(getText(dlg, IDC_ACC_USER));
  a.password = narrow(getText(dlg, IDC_ACC_PASS));
  if (a.name.empty()) a.name = a.email;
  if (a.user.empty()) a.user = a.email;
  return a;
}

// Escribe el estado del dialogo y avisa al lector de pantalla que cambio.
// Un texto estatico no avisa solo: sin este evento NVDA no lee el resultado.
void setStatus(HWND dlg, const std::wstring& text) {
  HWND h = GetDlgItem(dlg, IDC_ACC_STATUS);
  if (!h) return;
  SetWindowTextW(h, text.c_str());
  NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, h, OBJID_CLIENT, CHILDID_SELF);
}

// El usuario del correo es casi siempre la direccion completa. Se copia sola
// mientras lo escrito sea el comienzo de la direccion, y nunca pisa un usuario
// propio que ya no coincida con ese comienzo.
void syncUser(HWND dlg) {
  std::wstring email = getText(dlg, IDC_ACC_EMAIL);
  std::wstring user = getText(dlg, IDC_ACC_USER);
  if (email.empty()) return;
  if (user.empty() || (email.size() >= user.size() && email.compare(0, user.size(), user) == 0))
    setText(dlg, IDC_ACC_USER, email);
}

void applyDefaultsFor(HWND dlg, const std::wstring& email) {
  Account a = Account::newForEmail(narrow(email));
  setText(dlg, IDC_ACC_IMAP_HOST, widen(a.imapHost));
  setText(dlg, IDC_ACC_IMAP_PORT, std::to_wstring(a.imapPort));
  setText(dlg, IDC_ACC_SMTP_HOST, widen(a.smtpHost));
  setText(dlg, IDC_ACC_SMTP_PORT, std::to_wstring(a.smtpPort));
  CheckDlgButton(dlg, IDC_ACC_IMAP_TLS, BST_CHECKED);
  CheckDlgButton(dlg, IDC_ACC_SMTP_TLS, BST_CHECKED);
  CheckDlgButton(dlg, IDC_ACC_SMTP_STARTTLS, BST_UNCHECKED);
  syncUser(dlg);
}

INT_PTR CALLBACK accountsProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam) {
  AccountsState* st = (AccountsState*)GetWindowLongPtrW(dlg, GWLP_USERDATA);
  switch (msg) {
    case WM_INITDIALOG: {
      st = (AccountsState*)lParam;
      SetWindowLongPtrW(dlg, GWLP_USERDATA, (LPARAM)st);
      fillCombo(dlg, st);
      loadAccount(dlg, st);
      SetDlgItemTextW(dlg, IDC_ACC_HINT,
                      L"En Gmail hay que usar una contraseña de aplicación "
                      L"(myaccount.google.com/apppasswords), no la contraseña normal.");
      SetFocus(GetDlgItem(dlg, IDC_ACC_EMAIL));
      return FALSE;
    }
    case WM_COMMAND: {
      if (!st) break;
      int id = LOWORD(wParam);
      int code = HIWORD(wParam);
      if (id == IDC_ACC_COMBO && code == CBN_SELCHANGE) {
        st->index = (int)SendMessageW(GetDlgItem(dlg, IDC_ACC_COMBO), CB_GETCURSEL, 0, 0);
        loadAccount(dlg, st);
        return TRUE;
      }
      if (id == IDC_ACC_NEW) {
        st->index = -1;
        setText(dlg, IDC_ACC_NAME, L"");
        setText(dlg, IDC_ACC_EMAIL, L"");
        setText(dlg, IDC_ACC_PASS, L"");
        applyDefaultsFor(dlg, L"");
        setStatus(dlg, L"Cuenta nueva: escriba el correo y la contraseña.");
        SetFocus(GetDlgItem(dlg, IDC_ACC_EMAIL));
        return TRUE;
      }
      if (id == IDC_ACC_GOOGLE) {
        if (CORREO_GOOGLE_CLIENT_ID[0] == 0) {
          setStatus(dlg, L"Esta instalación no tiene configurado el acceso con Google.");
          return TRUE;
        }
        setStatus(dlg, L"Se abre el navegador. Entre con su cuenta de Google y vuelva al programa.");
        OAuthTokens tokens;
        std::string err;
        if (!oauthSignIn(dlg, CORREO_GOOGLE_CLIENT_ID, CORREO_GOOGLE_CLIENT_SECRET, tokens, err)) {
          setStatus(dlg, widen(err).c_str());
          return TRUE;
        }
        Account a = readAccount(dlg, st->index >= 0 && st->index < (int)st->cfg->accounts.size()
                                         ? &st->cfg->accounts[(size_t)st->index]
                                         : nullptr);
        a.useOAuth = true;
        a.oauthRefreshToken = tokens.refreshToken;
        a.oauthAccessToken = tokens.accessToken;
        a.oauthExpiresAt = tokens.expiresAt;
        a.password.clear();
        setText(dlg, IDC_ACC_PASS, L"");
        if (st->index >= 0 && st->index < (int)st->cfg->accounts.size())
          st->cfg->accounts[(size_t)st->index] = a;
        else {
          st->cfg->accounts.push_back(a);
          st->index = (int)st->cfg->accounts.size() - 1;
        }
        std::string errGuardar;
        if (!saveConfig(*st->cfg, errGuardar))
          setStatus(dlg, widen(errGuardar).c_str());
        else
          setStatus(dlg, L"Listo: esta cuenta entra con Google, sin contraseña.");
        fillCombo(dlg, st);
        return TRUE;
      }
      if (id == IDC_ACC_EMAIL && code == EN_CHANGE) {
        // Al escribir la direccion, los servidores se llenan solos (solo si estan vacios).
        std::wstring email = getText(dlg, IDC_ACC_EMAIL);
        std::wstring hostActual = getText(dlg, IDC_ACC_IMAP_HOST);
        if (!email.empty() && email.find(L'@') != std::wstring::npos && hostActual.empty()) {
          applyDefaultsFor(dlg, email);
          setStatus(dlg, L"Servidores completados solos. Ahora escriba la contraseña.");
        }
        syncUser(dlg);
        return TRUE;
      }
      if (id == IDC_ACC_PASS && code == EN_SETFOCUS) {
        std::wstring actual = getText(dlg, IDC_ACC_STATUS);
        if (actual.empty())
          setStatus(dlg, L"En Gmail va una contraseña de aplicación, no la normal.");
        return TRUE;
      }
      if (id == IDC_ACC_SAVE) {
        Account a = readAccount(dlg, st->index >= 0 && st->index < (int)st->cfg->accounts.size()
                                         ? &st->cfg->accounts[(size_t)st->index]
                                         : nullptr);
        if (a.email.empty()) {
          setStatus(dlg, L"Falta la dirección de correo.");
          SetFocus(GetDlgItem(dlg, IDC_ACC_EMAIL));
          return TRUE;
        }
        if (a.imapHost.empty()) {
          setStatus(dlg, L"Falta el servidor de entrada.");
          return TRUE;
        }
        if (st->index >= 0 && st->index < (int)st->cfg->accounts.size())
          st->cfg->accounts[(size_t)st->index] = a;
        else {
          st->cfg->accounts.push_back(a);
          st->index = (int)st->cfg->accounts.size() - 1;
        }
        std::string err;
        if (!saveConfig(*st->cfg, err))
          setStatus(dlg, widen(err).c_str());
        else
          setStatus(dlg, L"Cuenta guardada.");
        fillCombo(dlg, st);
        return TRUE;
      }
      if (id == IDC_ACC_DELETE) {
        if (st->index >= 0 && st->index < (int)st->cfg->accounts.size()) {
          if (MessageBoxW(dlg, L"Eliminar esta cuenta del programa?", L"Ol Producciones - Correo",
                          MB_ICONQUESTION | MB_YESNO) == IDYES) {
            st->cfg->accounts.erase(st->cfg->accounts.begin() + st->index);
            st->index = st->cfg->accounts.empty() ? -1 : 0;
            std::string err;
            saveConfig(*st->cfg, err);
            fillCombo(dlg, st);
            loadAccount(dlg, st);
            setStatus(dlg, L"Cuenta eliminada del programa.");
          }
        }
        return TRUE;
      }
      if (id == IDC_ACC_TEST) {
        Account a = readAccount(dlg, nullptr);
        setStatus(dlg, L"Probando la conexión, espere...");
        SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        MailService svc(a);
        std::string err;
        bool ok = svc.testConnection(err);
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        if (ok)
          setStatus(dlg, L"Conexión correcta: el servidor acepto la cuenta.");
        else {
          std::wstring text = L"Falló la conexión: " + widen(err);
          setStatus(dlg, text.c_str());
        }
        return TRUE;
      }
      if (id == IDC_ACC_CLOSE || id == IDCANCEL) {
        EndDialog(dlg, IDOK);
        return TRUE;
      }
      break;
    }
    default:
      break;
  }
  return FALSE;
}

struct SearchState {
  SearchQuery* query = nullptr;
  std::string* folder = nullptr;
};

std::string toImapDate(const std::wstring& text) {
  // acepta dd/mm/aaaa o dd-mm-aaaa y devuelve dd-Mon-yyyy
  static const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                 "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  std::wstring t = text;
  for (auto& c : t)
    if (c == L'-' || c == L'.') c = L'/';
  int d = 0, m = 0, y = 0;
  if (swscanf_s(t.c_str(), L"%d/%d/%d", &d, &m, &y) != 3) return std::string();
  if (d < 1 || d > 31 || m < 1 || m > 12 || y < 1990) return std::string();
  char buf[32];
  snprintf(buf, sizeof buf, "%02d-%s-%04d", d, months[m - 1], y);
  return buf;
}

INT_PTR CALLBACK searchProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam) {
  SearchState* st = (SearchState*)GetWindowLongPtrW(dlg, GWLP_USERDATA);
  switch (msg) {
    case WM_INITDIALOG: {
      st = (SearchState*)lParam;
      SetWindowLongPtrW(dlg, GWLP_USERDATA, (LPARAM)st);
      HWND combo = GetDlgItem(dlg, IDC_SEARCH_FOLDER);
      int selected = 0;
      for (size_t i = 0; i < g_app.boxes.size(); i++) {
        std::wstring name = widen(g_app.boxes[i].name);
        SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)name.c_str());
        if (st->folder && g_app.boxes[i].name == *st->folder) selected = (int)i;
      }
      SendMessageW(combo, CB_SETCURSEL, selected, 0);
      SetFocus(GetDlgItem(dlg, IDC_SEARCH_TEXT));
      return FALSE;
    }
    case WM_COMMAND: {
      if (!st) break;
      int id = LOWORD(wParam);
      if (id == IDC_SEARCH_GO) {
        st->query->text = narrow(getText(dlg, IDC_SEARCH_TEXT));
        st->query->from = narrow(getText(dlg, IDC_SEARCH_FROM));
        st->query->subject = narrow(getText(dlg, IDC_SEARCH_SUBJECT));
        st->query->since = toImapDate(getText(dlg, IDC_SEARCH_SINCE));
        st->query->before = toImapDate(getText(dlg, IDC_SEARCH_BEFORE));
        st->query->unseenOnly = IsDlgButtonChecked(dlg, IDC_SEARCH_UNSEEN) == BST_CHECKED;
        int sel = (int)SendMessageW(GetDlgItem(dlg, IDC_SEARCH_FOLDER), CB_GETCURSEL, 0, 0);
        if (sel >= 0 && sel < (int)g_app.boxes.size() && st->folder)
          *st->folder = g_app.boxes[(size_t)sel].name;
        if (st->query->text.empty() && st->query->from.empty() && st->query->subject.empty() &&
            st->query->since.empty() && st->query->before.empty() && !st->query->unseenOnly) {
          MessageBoxW(dlg, L"Escriba al menos un dato para buscar.", L"Ol Producciones - Correo",
                      MB_ICONINFORMATION | MB_OK);
          return TRUE;
        }
        EndDialog(dlg, IDOK);
        return TRUE;
      }
      if (id == IDCANCEL || id == IDC_SEARCH_CANCEL) {
        EndDialog(dlg, IDCANCEL);
        return TRUE;
      }
      break;
    }
    default:
      break;
  }
  return FALSE;
}

INT_PTR CALLBACK attachmentsProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam) {
  (void)lParam;
  switch (msg) {
    case WM_INITDIALOG: {
      HWND list = GetDlgItem(dlg, IDC_ATT_LIST);
      for (const auto& a : g_app.current.attachments) {
        std::wstring line = widen(a.filename) + L" (" + widen(fileSizeText(a.size)) + L")";
        SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)line.c_str());
      }
      if (g_app.current.attachments.empty()) {
        SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)L"(Este mensaje no trae adjuntos)");
      } else {
        SendMessageW(list, LB_SETCURSEL, 0, 0);
      }
      return FALSE;
    }
    case WM_COMMAND: {
      int id = LOWORD(wParam);
      if (id == IDC_ATT_SAVE) {
        int sel = (int)SendMessageW(GetDlgItem(dlg, IDC_ATT_LIST), LB_GETCURSEL, 0, 0);
        if (sel < 0 || sel >= (int)g_app.current.attachments.size()) return TRUE;
        const AttachmentInfo& att = g_app.current.attachments[(size_t)sel];
        wchar_t file[1024] = {0};
        wcsncpy_s(file, widen(att.filename).c_str(), 1023);
        OPENFILENAMEW ofn;
        ZeroMemory(&ofn, sizeof ofn);
        ofn.lStructSize = sizeof ofn;
        ofn.hwndOwner = dlg;
        ofn.lpstrFile = file;
        ofn.nMaxFile = 1024;
        ofn.lpstrFilter = L"Todos los archivos\0*.*\0";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER;
        ofn.lpstrTitle = L"Guardar el adjunto";
        if (!GetSaveFileNameW(&ofn)) return TRUE;
        Job job;
        job.kind = JOB_ATTACHMENT;
        job.accountIndex = g_app.accountIndex;
        job.folder = g_app.folder;
        job.uid = g_app.current.info.uid;
        job.attachment = att;
        job.destDir = narrow(file);
        setBusy(true, L"Descargando el adjunto...");
        launchJob(job);
        EndDialog(dlg, IDOK);
        return TRUE;
      }
      if (id == IDC_ATT_CLOSE || id == IDCANCEL) {
        EndDialog(dlg, IDOK);
        return TRUE;
      }
      break;
    }
    default:
      break;
  }
  return FALSE;
}

INT_PTR CALLBACK infoProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam) {
  (void)lParam;
  if (msg == WM_INITDIALOG) return TRUE;
  if (msg == WM_COMMAND) {
    int id = LOWORD(wParam);
    if (id == IDOK || id == IDCANCEL) {
      EndDialog(dlg, IDOK);
      return TRUE;
    }
  }
  return FALSE;
}

}  // namespace

bool showAccountsDialog(HWND parent, AppConfig& cfg) {
  AccountsState st;
  st.cfg = &cfg;
  st.index = cfg.accounts.empty() ? -1 : 0;
  INT_PTR r = DialogBoxParamW(g_app.hinst, MAKEINTRESOURCEW(IDD_ACCOUNTS), parent, accountsProc,
                              (LPARAM)&st);
  return r == IDOK;
}

bool showSearchDialog(HWND parent, SearchQuery& query, std::string& folder) {
  SearchState st;
  st.query = &query;
  st.folder = &folder;
  INT_PTR r = DialogBoxParamW(g_app.hinst, MAKEINTRESOURCEW(IDD_SEARCH), parent, searchProc,
                              (LPARAM)&st);
  return r == IDOK;
}

void showAttachmentsDialog(HWND parent) {
  if (g_app.current.info.uid == 0) {
    MessageBoxW(parent, L"Primero abra un mensaje para ver sus adjuntos.",
                L"Ol Producciones", MB_ICONINFORMATION | MB_OK);
    return;
  }
  DialogBoxParamW(g_app.hinst, MAKEINTRESOURCEW(IDD_ATTACHMENTS), parent, attachmentsProc, 0);
}

void showAboutDialog(HWND parent) {
  DialogBoxParamW(g_app.hinst, MAKEINTRESOURCEW(IDD_ABOUT), parent, infoProc, 0);
}

void showKeysDialog(HWND parent) {
  DialogBoxParamW(g_app.hinst, MAKEINTRESOURCEW(IDD_KEYS), parent, infoProc, 0);
}

}  // namespace ui
}  // namespace correo
