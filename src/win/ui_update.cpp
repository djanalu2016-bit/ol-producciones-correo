// Ventana y avisos de la actualizacion automatica.
//
// Todo se anuncia con la barra de estado y los eventos de accesibilidad de
// Windows: lo lee NVDA si esta abierto y, si no esta, no suena nada.
#include "winpre.h"
#include <windows.h>

#include <ctime>
#include <string>
#include <thread>

#include "account.h"
#include "resource.h"
#include "ui.h"
#include "updater.h"
#include "util.h"
#include "version.h"

namespace correo {
namespace ui {
namespace {

HWND g_dlgActualizacion = nullptr;
bool g_comprobando = false;
bool g_pidioElUsuario = false;
bool g_soloPrueba = false;
std::wstring g_textoDialogo;
std::string g_rutaInstalador;
bool g_descargada = false;

std::wstring textoDelDialogo(const std::wstring& version, const std::wstring& notas,
                             bool descargada) {
  std::wstring t;
  t += L"Versión nueva: ";
  t += version;
  t += L". La que tiene instalada es la ";
  t += widen(CORREO_VERSION);
  t += L".\r\n\r\n";
  if (!notas.empty()) {
    t += notas;
    t += L"\r\n\r\n";
  }
  if (descargada) {
    t += L"Ya se descargó y se comprobó que es la que publicó OL Producciones.\r\n\r\n";
    t += L"Al pulsar Instalar ahora se cierra el programa, se actualiza y se vuelve a abrir solo.";
  } else {
    t += L"Todavía no se pudo descargar. Puede intentarlo más tarde con Buscar actualizaciones.";
  }
  return t;
}

INT_PTR CALLBACK procActualizacion(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_INITDIALOG: {
      SetDlgItemTextW(dlg, IDC_UPD_TEXT, g_textoDialogo.c_str());
      SetDlgItemTextW(dlg, IDC_UPD_INSTALL, g_descargada ? L"&Instalar ahora" : L"&Aceptar");
      if (!g_descargada) ShowWindow(GetDlgItem(dlg, IDC_UPD_LATER), SW_HIDE);
      SetFocus(GetDlgItem(dlg, IDC_UPD_INSTALL));
      return FALSE;
    }
    case WM_COMMAND: {
      int id = LOWORD(wParam);
      if (id == IDC_UPD_INSTALL) {
        if (g_soloPrueba || !g_descargada) {
          DestroyWindow(dlg);
          return TRUE;
        }
        std::string err;
        if (!ejecutarInstalador(g_rutaInstalador, err)) {
          MessageBoxW(dlg, (L"No se pudo abrir el instalador.\r\n\r\n" + widen(err)).c_str(),
                      L"OL Producciones - Correo", MB_ICONERROR | MB_OK);
          return TRUE;
        }
        DestroyWindow(dlg);
        if (g_app.main) DestroyWindow(g_app.main);
        return TRUE;
      }
      if (id == IDC_UPD_LATER || id == IDCANCEL) {
        g_dlgActualizacion = nullptr;
        DestroyWindow(dlg);
        return TRUE;
      }
      break;
    }
    case WM_CLOSE:
      g_dlgActualizacion = nullptr;
      DestroyWindow(dlg);
      return TRUE;
  }
  return FALSE;
}

}  // namespace

bool g_dialogoPruebaActualizacion = false;

HWND ventanaActualizacion() { return g_dlgActualizacion; }

HWND mostrarDialogoActualizacion(const std::wstring& version, const std::wstring& notas,
                                 bool descargada, bool soloPrueba) {
  g_textoDialogo = textoDelDialogo(version, notas, descargada);
  g_descargada = descargada;
  g_soloPrueba = soloPrueba;
  HWND dlg = CreateDialogParamW(g_app.hinst, MAKEINTRESOURCEW(IDD_UPDATE), g_app.main,
                                procActualizacion, 0);
  g_dlgActualizacion = dlg;
  if (dlg) {
    ShowWindow(dlg, SW_SHOW);
    SetForegroundWindow(dlg);
  }
  return dlg;
}

void iniciarComprobacionActualizacion(bool manual) {
  if (g_comprobando || g_demoMode) return;
  g_comprobando = true;
  g_pidioElUsuario = manual;
  if (manual) announce(L"Buscando actualizaciones...");
  std::thread([]() {
    UpdateCheck r = comprobarActualizacion(CORREO_VERSION, true);
    UpdateUiResult* res = new UpdateUiResult();
    if (!r.ok) {
      res->estado = 3;
      res->error = widen(r.error);
    } else if (!r.hayNueva) {
      res->estado = 0;
    } else if (r.descargada) {
      res->estado = 1;
      res->version = r.version;
      res->notas = r.notas;
      res->ruta = r.rutaInstalador;
    } else {
      res->estado = 2;
      res->version = r.version;
      res->notas = r.notas;
      res->error = widen(r.error);
    }
    HWND destino = g_app.main;
    if (destino) PostMessageW(destino, WM_APP_UPDATE_DONE, 0, (LPARAM)res);
  }).detach();
}

void aplicarResultadoActualizacion(UpdateUiResult* resultado) {
  if (!resultado) return;
  g_comprobando = false;
  bool manual = g_pidioElUsuario;
  g_pidioElUsuario = false;
  g_app.cfg.lastUpdateCheck = (long long)std::time(nullptr);
  std::string err;
  saveConfig(g_app.cfg, err);

  switch (resultado->estado) {
    case 1: {
      g_rutaInstalador = resultado->ruta;
      if (manual || g_app.cfg.autoUpdate == 1) {
        announce((L"Hay una versión nueva: " + widen(resultado->version)).c_str());
        mostrarDialogoActualizacion(widen(resultado->version), widen(resultado->notas), true,
                                    false);
      } else {
        // autoUpdate == 2: se instala sin preguntar.
        announce(L"Actualizando el programa...");
        std::string e;
        if (!ejecutarInstalador(resultado->ruta, e)) {
          announce(L"No se pudo actualizar. Se puede reintentar desde Ayuda.");
        } else if (g_app.main) {
          DestroyWindow(g_app.main);
        }
      }
      break;
    }
    case 2:
      announce(L"Hay una versión nueva pero no se pudo descargar.");
      if (manual) {
        MessageBoxW(g_app.main,
                    (L"Hay una versión nueva (" + widen(resultado->version) +
                     L"), pero no se pudo descargar.\r\n\r\n" + resultado->error)
                        .c_str(),
                    L"OL Producciones - Correo", MB_ICONWARNING | MB_OK);
      }
      break;
    case 3:
      if (manual) {
        MessageBoxW(g_app.main,
                    (L"No se pudo comprobar si hay una versión nueva.\r\n\r\n" + resultado->error)
                        .c_str(),
                    L"OL Producciones - Correo", MB_ICONWARNING | MB_OK);
      }
      announce(L"No se pudo comprobar si hay actualizaciones.");
      break;
    default:
      if (manual) {
        MessageBoxW(g_app.main, L"Ya tiene la última versión.", L"OL Producciones - Correo",
                    MB_ICONINFORMATION | MB_OK);
      }
      announce(L"El programa está al día.");
      break;
  }
  delete resultado;
}

void comprobarActualizacionAlArrancar() {
  if (g_demoMode) return;
  if (g_app.cfg.autoUpdate <= 0) return;
  long long ahora = (long long)std::time(nullptr);
  const long long kUnDia = 24 * 60 * 60;
  if (g_app.cfg.lastUpdateCheck > 0 && ahora - g_app.cfg.lastUpdateCheck < kUnDia) return;
  iniciarComprobacionActualizacion(false);
}

}  // namespace ui
}  // namespace correo
