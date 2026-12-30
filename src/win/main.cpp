#include "winpre.h"
#include <windows.h>
#include <commctrl.h>

#include <cstdarg>
#include <cstdio>
#include <string>

static std::string g_selftestLog;

static void logLine(const char* fmt, ...) {
  char buf[1024];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, sizeof buf, fmt, args);
  va_end(args);
  g_selftestLog += buf;
  g_selftestLog += "\n";
}

static void flushLog() {
  FILE* f = fopen("selftest-ui.txt", "wb");
  if (f) {
    fwrite(g_selftestLog.data(), 1, g_selftestLog.size(), f);
    fclose(f);
  }
  printf("%s", g_selftestLog.c_str());
}

#include "account.h"
#include "imap.h"
#include "ui.h"
#include "util.h"

using namespace correo;
using namespace correo::ui;

#pragma comment(lib, "comctl32.lib")

int runSelfTestUi();
int runSelfTestNet();

int APIENTRY wWinMain(HINSTANCE hinst, HINSTANCE, LPWSTR cmdLine, int nCmdShow) {
  std::wstring args = cmdLine ? cmdLine : L"";
  if (args.find(L"--selftest-net") != std::wstring::npos) return runSelfTestNet();
  if (args.find(L"--selftest-ui") != std::wstring::npos) return runSelfTestUi();
  if (args.find(L"--demo-ui") != std::wstring::npos) g_demoMode = true;
  if (args.find(L"--update-dialog-test") != std::wstring::npos)
    g_dialogoPruebaActualizacion = true;

  INITCOMMONCONTROLSEX icc;
  icc.dwSize = sizeof icc;
  icc.dwICC = ICC_TREEVIEW_CLASSES | ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES;
  InitCommonControlsEx(&icc);
  Socket::globalInit(*(new std::string()));

  if (!createMainWindow(hinst, nCmdShow)) return 1;
  return 0;
}

int runSelfTestNet() {
  std::string err;
  Socket::globalInit(err);
  ImapClient imap("imap.gmail.com", 993, true, "prueba@example.com", "clave-invalida", 20000);
  bool connected = imap.connect(err);
  if (!connected) {
    printf("FALLO conexion TLS: %s\n", err.c_str());
    return 2;
  }
  imap.logout();
  ImapClient real("mail.olproducciones.com", 993, true, "prueba@example.com", "clave-invalida", 20000);
  bool connected2 = real.connect(err);
  if (!connected2) {
    printf("FALLO conexion TLS al servidor de las emisoras: %s\n", err.c_str());
    return 3;
  }
  real.logout();
  printf("OK cifrado TLS contra dos servidores reales\n");
  return 0;
}

int runSelfTestUi() {
  INITCOMMONCONTROLSEX icc;
  icc.dwSize = sizeof icc;
  icc.dwICC = ICC_TREEVIEW_CLASSES | ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES;
  InitCommonControlsEx(&icc);
  g_demoMode = true;
  if (!createMainWindow(GetModuleHandleW(nullptr), SW_HIDE)) {
    logLine("FALLO no se pudo crear la ventana");
    flushLog();
    return 1;
  }
  HWND main = g_app.main;
  RECT client;
  GetClientRect(main, &client);
  int problems = 0;
  HWND panes[3] = {g_app.tree, g_app.list, g_app.body};
  const char* names[3] = {"arbol de carpetas", "lista de mensajes", "lectura"};
  RECT rects[3];
  for (int i = 0; i < 3; i++) {
    if (!panes[i]) {
      logLine("FALLO falta el panel %s", names[i]);
      problems++;
      continue;
    }
    GetWindowRect(panes[i], &rects[i]);
    MapWindowPoints(HWND_DESKTOP, main, (POINT*)&rects[i], 2);
    if (rects[i].right <= rects[i].left || rects[i].bottom <= rects[i].top) {
      logLine("FALLO el panel %s no tiene tamano", names[i]);
      problems++;
    }
    if (rects[i].right > client.right + 1 || rects[i].bottom > client.bottom + 1) {
      logLine("FALLO el panel %s se sale de la ventana", names[i]);
      problems++;
    }
    LONG style = GetWindowLongW(panes[i], GWL_STYLE);
    if (!(style & WS_TABSTOP)) {
      logLine("FALLO el panel %s no se puede alcanzar con Tab", names[i]);
      problems++;
    }
  }
  for (int i = 0; i < 3; i++)
    for (int k = i + 1; k < 3; k++) {
      RECT a = rects[i], b = rects[k];
      RECT inter;
      if (IntersectRect(&inter, &a, &b)) {
        logLine("FALLO los paneles %s y %s se solapan", names[i], names[k]);
        problems++;
      }
    }
  if (!g_app.status) {
    logLine("FALLO falta la barra de estado");
    problems++;
  }
  {
    int conNombre = 0;
    for (int i = 0; i < 5; i++) {
      if (!g_app.botones[i]) continue;
      wchar_t texto[64] = {0};
      GetWindowTextW(g_app.botones[i], texto, 63);
      RECT rb;
      GetWindowRect(g_app.botones[i], &rb);
      logLine("boton %d: '%ls' %d x %d", i, texto, (int)(rb.right - rb.left),
              (int)(rb.bottom - rb.top));
      if (texto[0] && rb.right > rb.left && rb.bottom > rb.top) conNombre++;
    }
    if (conNombre != 5) {
      logLine("FALLO hay %d botones visibles con nombre y deberian ser 5", conNombre);
      problems++;
    }
  }
  wchar_t title[256];
  GetWindowTextW(main, title, 256);
  if (std::wstring(title).find(L"OL Producciones") == std::wstring::npos) {
    logLine("FALLO el titulo no lleva el nombre de la app");
    problems++;
  }
  if (problems == 0)
    logLine("OK interfaz: paneles, tamano, tabulador y titulo correctos");
  logLine("mensajes en la lista de la ventana: %d", (int)g_app.messages.size());
  DestroyWindow(main);
  flushLog();
  return problems == 0 ? 0 : 1;
}
