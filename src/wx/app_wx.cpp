// Interfaz del gestor de correo con wxWidgets.
// El nucleo (IMAP, SMTP, cuentas, cifrado) es el mismo que usa la version Win32:
// solo cambia la capa de ventana.
#include <wx/wx.h>
#include <wx/listctrl.h>
#include <wx/splitter.h>
#include <wx/treectrl.h>
#include <wx/textctrl.h>
#include <wx/toolbar.h>

#include <string>
#include <vector>

#include "account.h"
#include "message.h"
#include "util.h"
#include "version.h"

using namespace correo;

namespace {

enum {
  ID_NUEVO = 1000,
  ID_RESPONDER,
  ID_REENVIAR,
  ID_ELIMINAR,
  ID_ACTUALIZAR,
  ID_BUSCAR,
  ID_CUENTAS,
  ID_SALIR,
  ID_AYUDA,
  ID_PANEL_SIGUIENTE,
  ID_ARBOL,
  ID_LISTA,
  ID_LECTURA
};

struct Fila {
  std::string de;
  std::string asunto;
  std::string fecha;
  bool leido = false;
  std::string cuerpo;
};

class Ventana : public wxFrame {
 public:
  Ventana();

 private:
  void CrearMenus();
  void CrearBarra();
  void CrearPaneles();
  void CargarDemostracion();
  void MostrarVistaPrevia();
  void PanelSiguiente(bool atras);
  void Enfocar(wxWindow* destino, const wxString& nombre);
  void Avisar(const wxString& texto);

  wxTreeCtrl* arbol_ = nullptr;
  wxListCtrl* lista_ = nullptr;
  wxTextCtrl* lectura_ = nullptr;
  wxSplitterWindow* divisorPrincipal_ = nullptr;
  wxSplitterWindow* divisorDerecho_ = nullptr;
  std::vector<Fila> filas_;

  void AlSeleccionar(wxListEvent& evento);
  void AlActivar(wxListEvent& evento);
  void AlTeclaPanel(wxKeyEvent& evento);
  void AlComando(wxCommandEvent& evento);
};

Ventana::Ventana()
    : wxFrame(nullptr, wxID_ANY, "OL Producciones", wxDefaultPosition, wxSize(1100, 720)) {
  CrearMenus();
  CrearBarra();
  CrearPaneles();
  CreateStatusBar(3);
  SetStatusText("Listo", 0);
  CargarDemostracion();
  SetMinSize(wxSize(640, 420));
  Centre();
}

void Ventana::CrearMenus() {
  wxMenuBar* barra = new wxMenuBar();

  wxMenu* archivo = new wxMenu();
  archivo->Append(ID_CUENTAS, "&Cuentas de correo...");
  archivo->AppendSeparator();
  archivo->Append(ID_SALIR, "&Salir");

  wxMenu* correo = new wxMenu();
  correo->Append(ID_NUEVO, "&Nuevo mensaje\tCtrl+N");
  correo->Append(ID_RESPONDER, "&Responder\tCtrl+R");
  correo->Append(ID_REENVIAR, "Reenviar\tCtrl+Mayus+R");
  correo->AppendSeparator();
  correo->Append(ID_ELIMINAR, "&Eliminar");
  correo->AppendSeparator();
  correo->Append(ID_ACTUALIZAR, "A&ctualizar\tF5");
  correo->Append(ID_BUSCAR, "&Buscar...\tCtrl+F");

  wxMenu* ver = new wxMenu();
  ver->Append(ID_PANEL_SIGUIENTE, "Panel &siguiente\tF6");
  ver->AppendSeparator();
  ver->Append(ID_ARBOL, "&Carpetas");
  ver->Append(ID_LISTA, "&Mensajes");
  ver->Append(ID_LECTURA, "&Lectura");

  wxMenu* ayuda = new wxMenu();
  ayuda->Append(ID_AYUDA, "&Teclas y ayuda\tF1");

  barra->Append(archivo, "&Archivo");
  barra->Append(correo, "&Correo");
  barra->Append(ver, "&Ver");
  barra->Append(ayuda, "A&yuda");
  SetMenuBar(barra);

  Bind(wxEVT_MENU, &Ventana::AlComando, this);
}

void Ventana::CrearBarra() {
  wxToolBar* barra = CreateToolBar(wxTB_HORIZONTAL | wxTB_FLAT | wxTB_TEXT);
  barra->SetToolBitmapSize(wxSize(16, 16));
  barra->AddTool(ID_NUEVO, "Nuevo", wxNullBitmap, "Escribir un mensaje nuevo");
  barra->AddTool(ID_RESPONDER, "Responder", wxNullBitmap, "Responder al mensaje");
  barra->AddTool(ID_REENVIAR, "Reenviar", wxNullBitmap, "Reenviar el mensaje");
  barra->AddTool(ID_ELIMINAR, "Eliminar", wxNullBitmap, "Eliminar el mensaje");
  barra->AddTool(ID_ACTUALIZAR, "Actualizar", wxNullBitmap, "Buscar mensajes nuevos");
  barra->Realize();
}

void Ventana::CrearPaneles() {
  divisorPrincipal_ = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                           wxSP_LIVE_UPDATE | wxSP_3D);
  arbol_ = new wxTreeCtrl(divisorPrincipal_, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                          wxTR_HAS_BUTTONS | wxTR_LINES_AT_ROOT | wxTR_SINGLE | wxBORDER_SIMPLE);
  arbol_->SetName("Carpetas");

  divisorDerecho_ = new wxSplitterWindow(divisorPrincipal_, wxID_ANY, wxDefaultPosition,
                                         wxDefaultSize, wxSP_LIVE_UPDATE | wxSP_3D);
  lista_ = new wxListCtrl(divisorDerecho_, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                          wxLC_REPORT | wxLC_SINGLE_SEL | wxBORDER_SIMPLE);
  lista_->SetName("Mensajes");
  lista_->AppendColumn("De", wxLIST_FORMAT_LEFT, 190);
  lista_->AppendColumn("Asunto", wxLIST_FORMAT_LEFT, 430);
  lista_->AppendColumn("Fecha", wxLIST_FORMAT_LEFT, 130);
  lista_->AppendColumn("Estado", wxLIST_FORMAT_LEFT, 90);

  lectura_ = new wxTextCtrl(divisorDerecho_, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                            wxTE_MULTILINE | wxTE_READONLY | wxTE_RICH2 | wxBORDER_SIMPLE);
  lectura_->SetName("Lectura del mensaje");

  divisorDerecho_->SplitHorizontally(lista_, lectura_, 300);
  divisorDerecho_->SetMinimumPaneSize(120);
  divisorPrincipal_->SplitVertically(arbol_, divisorDerecho_, 270);
  divisorPrincipal_->SetMinimumPaneSize(160);

  wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(divisorPrincipal_, 1, wxEXPAND);
  SetSizer(sizer);

  lista_->Bind(wxEVT_LIST_ITEM_SELECTED, &Ventana::AlSeleccionar, this);
  lista_->Bind(wxEVT_LIST_ITEM_ACTIVATED, &Ventana::AlActivar, this);
  Bind(wxEVT_CHAR_HOOK, &Ventana::AlTeclaPanel, this);
}

void Ventana::CargarDemostracion() {
  wxTreeItemId cuenta = arbol_->AddRoot("OL Producciones (contacto@olproducciones.com)");
  arbol_->AppendItem(cuenta, "Bandeja de entrada (2 sin leer)");
  arbol_->AppendItem(cuenta, "Enviados");
  arbol_->AppendItem(cuenta, "Borradores");
  arbol_->AppendItem(cuenta, "Papelera");
  arbol_->Expand(cuenta);

  filas_ = {
      {"Programas", "Prueba con adjunto", "06/12/2025", true,
       "Hola Ana: te mando el archivo de prueba adjunto.\r\n"},
      {"Corazon Apasionado", "Programación de la semana", "06/12/2025", true,
       "Hola Ana: esta es la programación de la semana.\r\n"},
      {"Ruben Lopez", "Bienvenida a OL Producciones", "06/12/2025", false,
       "Hola Ana, este es el gestor de correo de OL Producciones.\r\n"}};

  for (size_t i = 0; i < filas_.size(); i++) {
    long fila = lista_->InsertItem((long)i, wxString::FromUTF8(filas_[i].de));
    lista_->SetItem(fila, 1, wxString::FromUTF8(filas_[i].asunto));
    lista_->SetItem(fila, 2, wxString::FromUTF8(filas_[i].fecha));
    lista_->SetItem(fila, 3, filas_[i].leido ? "Leído" : "Sin leer");
  }
  if (!filas_.empty()) {
    lista_->SetItemState(0, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                         wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
    MostrarVistaPrevia();
  }
  SetStatusText("3 mensajes", 1);
  SetStatusText("contacto@olproducciones.com / Bandeja de entrada", 2);
}

void Ventana::MostrarVistaPrevia() {
  long fila = lista_->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
  if (fila < 0 || fila >= (long)filas_.size()) return;
  const Fila& f = filas_[(size_t)fila];
  wxString texto;
  texto << "De: " << wxString::FromUTF8(f.de) << "\r\n";
  texto << "Asunto: " << wxString::FromUTF8(f.asunto) << "\r\n\r\n";
  texto << wxString::FromUTF8(f.cuerpo);
  lectura_->ChangeValue(texto);
  lectura_->SetInsertionPoint(0);
  lectura_->ShowPosition(0);
}

void Ventana::AlSeleccionar(wxListEvent&) { MostrarVistaPrevia(); }

void Ventana::AlActivar(wxListEvent&) {
  MostrarVistaPrevia();
  lectura_->SetFocus();
  Avisar("Mensaje abierto");
}

void Ventana::AlTeclaPanel(wxKeyEvent& evento) {
  if (evento.GetKeyCode() == WXK_TAB) {
    PanelSiguiente(evento.ShiftDown());
    return;
  }
  if (evento.GetKeyCode() == WXK_F6) {
    PanelSiguiente(false);
    return;
  }
  evento.Skip();
}

void Ventana::PanelSiguiente(bool atras) {
  wxWindow* orden[3] = {arbol_, lista_, lectura_};
  const wxString nombres[3] = {"Carpetas", "Lista de mensajes", "Lectura del mensaje"};
  wxWindow* actual = wxWindow::FindFocus();
  int indice = -1;
  for (int i = 0; i < 3; i++)
    if (orden[i] == actual) indice = i;
  int siguiente;
  if (indice < 0)
    siguiente = 0;
  else
    siguiente = atras ? (indice + 2) % 3 : (indice + 1) % 3;
  Enfocar(orden[siguiente], nombres[siguiente]);
}

void Ventana::Enfocar(wxWindow* destino, const wxString& nombre) {
  if (!destino) return;
  destino->SetFocus();
  Avisar(nombre);
}

void Ventana::Avisar(const wxString& texto) { SetStatusText(texto, 0); }

void Ventana::AlComando(wxCommandEvent& evento) {
  switch (evento.GetId()) {
    case ID_SALIR:
      Close(true);
      break;
    case ID_PANEL_SIGUIENTE:
      PanelSiguiente(false);
      break;
    case ID_ARBOL:
      Enfocar(arbol_, "Carpetas");
      break;
    case ID_LISTA:
      Enfocar(lista_, "Lista de mensajes");
      break;
    case ID_LECTURA:
      Enfocar(lectura_, "Lectura del mensaje");
      break;
    case ID_ACTUALIZAR:
      Avisar("Buscando mensajes...");
      break;
    case ID_NUEVO:
      Avisar("Mensaje nuevo");
      break;
    default:
      evento.Skip();
      break;
  }
}

class Aplicacion : public wxApp {
 public:
  bool OnInit() override {
    Ventana* ventana = new Ventana();
    ventana->Show(true);
    return true;
  }
};

}  // namespace

wxIMPLEMENT_APP(Aplicacion);
