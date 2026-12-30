// Interfaz del gestor de correo con wxWidgets.
// El nucleo (IMAP, SMTP, cuentas, cifrado) es el mismo que usa la version Win32:
// solo cambia la capa de ventana.
#include <wx/wx.h>
#include <wx/dialog.h>
#include <wx/listbox.h>
#include <wx/listctrl.h>
#include <wx/splitter.h>
#include <wx/textctrl.h>
#include <wx/toolbar.h>
#include <wx/treectrl.h>

#include <cctype>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "account.h"
#include "message.h"
#include "service.h"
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

std::wstring aWide(const std::string& s) { return utf8ToWide(s); }
wxString aWx(const std::string& s) { return wxString::FromUTF8(s); }

std::string nombreCarpeta(const std::string& raw) {
  std::string up;
  for (char c : raw) up.push_back((char)toupper((unsigned char)c));
  if (up == "INBOX") return "Bandeja de entrada";
  if (up == "SENT" || up == "SENT ITEMS" || up == "SENT MESSAGES" || up == "SENT MAIL")
    return "Enviados";
  if (up == "DRAFTS" || up == "DRAFT") return "Borradores";
  if (up == "TRASH" || up == "DELETED ITEMS" || up == "DELETED MESSAGES" || up == "BIN")
    return "Papelera";
  if (up == "JUNK" || up == "SPAM" || up == "JUNK E-MAIL" || up == "BULK MAIL")
    return "Correo no deseado";
  if (up == "ARCHIVE" || up == "ARCHIVES") return "Archivados";
  return raw;
}

class NodoDatos : public wxTreeItemData {
 public:
  NodoDatos(int cuenta, const std::string& carpeta) : cuenta(cuenta), carpeta(carpeta) {}
  int cuenta;
  std::string carpeta;
};

// Dialogo de cuentas: la misma informacion que guarda el nucleo.
class DialogoCuentas : public wxDialog {
 public:
  DialogoCuentas(wxWindow* padre, AppConfig& cfg)
      : wxDialog(padre, wxID_ANY, "Cuentas de correo - OL Producciones", wxDefaultPosition,
                 wxSize(560, 480)),
        cfg_(cfg) {
    wxBoxSizer* principal = new wxBoxSizer(wxHORIZONTAL);

    lista_ = new wxListBox(this, wxID_ANY, wxDefaultPosition, wxSize(180, -1));
    lista_->SetName("Cuentas");
    principal->Add(lista_, 0, wxEXPAND | wxALL, 8);

    wxFlexGridSizer* campos = new wxFlexGridSizer(2, 6, 6);
    campos->AddGrowableCol(1, 1);
    auto agregar = [&](const wxString& etiqueta, wxTextCtrl*& destino, bool clave = false) {
      campos->Add(new wxStaticText(this, wxID_ANY, etiqueta), 0, wxALIGN_CENTER_VERTICAL);
      destino = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                               clave ? wxTE_PASSWORD : 0);
      destino->SetName(etiqueta);
      campos->Add(destino, 1, wxEXPAND);
    };
    agregar("Nombre:", nombre_);
    agregar("Correo:", correo_);
    agregar("Servidor de entrada:", imapHost_);
    agregar("Puerto de entrada:", imapPort_);
    agregar("Servidor de salida:", smtpHost_);
    agregar("Puerto de salida:", smtpPort_);
    agregar("Usuario:", usuario_);
    agregar("Contraseña:", clave_, true);

    wxBoxSizer* derecha = new wxBoxSizer(wxVERTICAL);
    derecha->Add(campos, 0, wxEXPAND | wxALL, 8);

    ayuda_ = new wxStaticText(
        this, wxID_ANY,
        "En Gmail hay que usar una contraseña de aplicación "
        "(myaccount.google.com/apppasswords), no la contraseña normal.");
    ayuda_->Wrap(330);
    derecha->Add(ayuda_, 0, wxEXPAND | wxLEFT | wxRIGHT, 8);

    estado_ = new wxStaticText(this, wxID_ANY, "");
    estado_->SetName("Estado de la cuenta");
    derecha->Add(estado_, 0, wxEXPAND | wxALL, 8);

    wxBoxSizer* botones = new wxBoxSizer(wxHORIZONTAL);
    auto boton = [&](const wxString& texto, wxWindowID id) {
      wxButton* b = new wxButton(this, id, texto);
      botones->Add(b, 0, wxRIGHT, 6);
      return b;
    };
    boton("Nuevo", wxID_NEW);
    boton("Guardar", wxID_SAVE);
    boton("Probar conexión", wxID_APPLY);
    boton("Eliminar", wxID_DELETE);
    derecha->Add(botones, 0, wxALL, 8);

    principal->Add(derecha, 1, wxEXPAND);
    SetSizer(principal);

    Bind(wxEVT_LISTBOX, &DialogoCuentas::AlElegir, this);
    Bind(wxEVT_BUTTON, &DialogoCuentas::AlBoton, this);
    CargarLista();
  }

 private:
  void CargarLista() {
    lista_->Clear();
    for (const auto& a : cfg_.accounts) lista_->Append(aWx(a.name.empty() ? a.email : a.name));
    if (!cfg_.accounts.empty()) {
      lista_->SetSelection(0);
      Mostrar(0);
    }
  }

  void Mostrar(int i) {
    if (i < 0 || i >= (int)cfg_.accounts.size()) return;
    const Account& a = cfg_.accounts[(size_t)i];
    nombre_->SetValue(aWx(a.name));
    correo_->SetValue(aWx(a.email));
    imapHost_->SetValue(aWx(a.imapHost));
    imapPort_->SetValue(wxString::Format("%d", a.imapPort));
    smtpHost_->SetValue(aWx(a.smtpHost));
    smtpPort_->SetValue(wxString::Format("%d", a.smtpPort));
    usuario_->SetValue(aWx(a.user));
    clave_->SetValue(aWx(a.password));
  }

  void LeerCampos(int i) {
    if (i < 0 || i >= (int)cfg_.accounts.size()) return;
    Account& a = cfg_.accounts[(size_t)i];
    a.name = nombre_->GetValue().ToStdString();
    a.email = correo_->GetValue().ToStdString();
    a.imapHost = imapHost_->GetValue().ToStdString();
    a.imapPort = wxAtoi(imapPort_->GetValue());
    a.smtpHost = smtpHost_->GetValue().ToStdString();
    a.smtpPort = wxAtoi(smtpPort_->GetValue());
    a.user = usuario_->GetValue().ToStdString();
    a.password = clave_->GetValue().ToStdString();
  }

  void AlElegir(wxCommandEvent&) { Mostrar(lista_->GetSelection()); }

  void AlBoton(wxCommandEvent& evento) {
    int i = lista_->GetSelection();
    switch (evento.GetId()) {
      case wxID_NEW: {
        Account a = Account::newForEmail("contacto@olproducciones.com");
        a.name = "OL Producciones";
        cfg_.accounts.push_back(a);
        CargarLista();
        lista_->SetSelection((int)cfg_.accounts.size() - 1);
        Mostrar((int)cfg_.accounts.size() - 1);
        correo_->SetFocus();
        estado_->SetLabel("Escriba la dirección y la contraseña.");
        break;
      }
      case wxID_SAVE: {
        LeerCampos(i);
        std::string err;
        if (!saveConfig(cfg_, err)) {
          estado_->SetLabel("No se pudo guardar: " + aWx(err));
        } else {
          estado_->SetLabel("Guardado.");
          CargarLista();
        }
        break;
      }
      case wxID_APPLY: {
        LeerCampos(i);
        if (i < 0 || i >= (int)cfg_.accounts.size()) break;
        estado_->SetLabel("Probando la conexión...");
        Account cuenta = cfg_.accounts[(size_t)i];
        wxString* resultado = new wxString();
        std::thread([this, cuenta, resultado]() {
          std::string err;
          MailService svc(cuenta);
          bool ok = svc.testConnection(err);
          *resultado = ok ? "La conexión funcionó." : ("No se pudo conectar: " + aWx(err));
          wxTheApp->CallAfter([this, resultado]() {
            estado_->SetLabel(*resultado);
            delete resultado;
          });
        }).detach();
        break;
      }
      case wxID_DELETE: {
        if (i < 0 || i >= (int)cfg_.accounts.size()) break;
        cfg_.accounts.erase(cfg_.accounts.begin() + i);
        std::string err;
        saveConfig(cfg_, err);
        CargarLista();
        estado_->SetLabel("Cuenta eliminada.");
        break;
      }
      default:
        break;
    }
  }

  AppConfig& cfg_;
  wxListBox* lista_ = nullptr;
  wxTextCtrl* nombre_ = nullptr;
  wxTextCtrl* correo_ = nullptr;
  wxTextCtrl* imapHost_ = nullptr;
  wxTextCtrl* imapPort_ = nullptr;
  wxTextCtrl* smtpHost_ = nullptr;
  wxTextCtrl* smtpPort_ = nullptr;
  wxTextCtrl* usuario_ = nullptr;
  wxTextCtrl* clave_ = nullptr;
  wxStaticText* ayuda_ = nullptr;
  wxStaticText* estado_ = nullptr;
};

class Ventana : public wxFrame {
 public:
  Ventana();

 private:
  void CrearMenus();
  void CrearBarra();
  void CrearPaneles();
  void CargarCuentas();
  void CargarCarpetas(int cuenta);
  void CargarMensajes();
  void LlenarLista();
  void MostrarVistaPrevia(bool marcarLeido);
  void PanelSiguiente(bool atras);
  void Enfocar(wxWindow* destino, const wxString& nombre);
  void Avisar(const wxString& texto);
  void Ocupado(bool ocupado, const wxString& texto);

  void AlSeleccionArbol(wxTreeEvent& evento);
  void AlSeleccionar(wxListEvent& evento);
  void AlActivar(wxListEvent& evento);
  void AlTecla(wxKeyEvent& evento);
  void AlComando(wxCommandEvent& evento);

  AppConfig cfg_;
  int cuenta_ = 0;
  std::string carpeta_;
  std::vector<MailboxInfo> cajas_;
  std::vector<MessageSummary> mensajes_;
  FullMessage actual_;
  std::map<std::string, FullMessage> cache_;
  bool vivo_ = true;
  int generacion_ = 0;

  wxTreeCtrl* arbol_ = nullptr;
  wxListCtrl* lista_ = nullptr;
  wxTextCtrl* lectura_ = nullptr;
  wxSplitterWindow* divisorPrincipal_ = nullptr;
  wxSplitterWindow* divisorDerecho_ = nullptr;
};

Ventana::Ventana()
    : wxFrame(nullptr, wxID_ANY, "OL Producciones", wxDefaultPosition, wxSize(1100, 720)) {
  CrearMenus();
  CrearBarra();
  CrearPaneles();
  CreateStatusBar(3);
  SetStatusText("Listo", 0);
  SetMinSize(wxSize(640, 420));
  Centre();
  CargarCuentas();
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

  arbol_->Bind(wxEVT_TREE_SEL_CHANGED, &Ventana::AlSeleccionArbol, this);
  lista_->Bind(wxEVT_LIST_ITEM_SELECTED, &Ventana::AlSeleccionar, this);
  lista_->Bind(wxEVT_LIST_ITEM_ACTIVATED, &Ventana::AlActivar, this);
  Bind(wxEVT_CHAR_HOOK, &Ventana::AlTecla, this);
}

void Ventana::Ocupado(bool ocupado, const wxString& texto) {
  if (arbol_) arbol_->Enable(!ocupado);
  if (lista_) lista_->Enable(!ocupado);
  if (!texto.empty()) Avisar(texto);
}

void Ventana::Avisar(const wxString& texto) { SetStatusText(texto, 0); }

void Ventana::CargarCuentas() {
  std::string err;
  cfg_ = AppConfig();
  loadConfig(cfg_, err);
  arbol_->DeleteAllItems();
  wxTreeItemId raiz;
  for (size_t i = 0; i < cfg_.accounts.size(); i++) {
    const Account& a = cfg_.accounts[i];
    wxString etiqueta = aWx(a.name.empty() ? a.email : a.name);
    if (etiqueta.Find(aWx(a.email)) == wxNOT_FOUND) etiqueta += " (" + aWx(a.email) + ")";
    if (!raiz.IsOk())
      raiz = arbol_->AddRoot(etiqueta, -1, -1, new NodoDatos((int)i, ""));
    else
      arbol_->AppendItem(raiz, etiqueta, -1, -1, new NodoDatos((int)i, ""));
  }
  if (cfg_.accounts.empty()) {
    Avisar("Agregue una cuenta para empezar.");
    DialogoCuentas dlg(this, cfg_);
    dlg.ShowModal();
    std::string err2;
    cfg_ = AppConfig();
    loadConfig(cfg_, err2);
    if (!cfg_.accounts.empty()) {
      CargarCuentas();
    } else {
      Avisar("Sin cuentas. Use Archivo > Cuentas de correo.");
    }
    return;
  }
  cuenta_ = 0;
  CargarCarpetas(0);
}

void Ventana::CargarCarpetas(int cuenta) {
  if (cuenta < 0 || cuenta >= (int)cfg_.accounts.size()) return;
  cuenta_ = cuenta;
  Ocupado(true, "Conectando con el servidor de correo...");
  Account acct = cfg_.accounts[(size_t)cuenta];
  int gen = ++generacion_;
  std::thread([this, acct, gen]() {
    MailService svc(acct);
    std::vector<MailboxInfo> cajas;
    std::string err;
    bool ok = svc.listFolders(cajas, err);
    wxString error = aWx(err);
    wxTheApp->CallAfter([this, ok, cajas, error, gen]() {
      if (!vivo_ || gen != generacion_) return;
      Ocupado(false, "");
      if (!ok) {
        wxMessageBox("No se pudieron leer las carpetas.\r\n\r\n" + error, "OL Producciones",
                     wxOK | wxICON_ERROR, this);
        Avisar("No se pudieron leer las carpetas.");
        return;
      }
      cajas_ = cajas;
      wxTreeItemId raiz = arbol_->GetRootItem();
      while (raiz.IsOk() && arbol_->GetItemData(raiz) &&
             static_cast<NodoDatos*>(arbol_->GetItemData(raiz))->cuenta != cuenta_)
        raiz = arbol_->GetNextSibling(raiz);
      if (!raiz.IsOk()) raiz = arbol_->GetRootItem();
      arbol_->DeleteChildren(raiz);
      for (const auto& b : cajas_) {
        wxString texto = aWx(nombreCarpeta(b.name));
        if (b.unseen) texto += wxString::Format(" (%u sin leer)", (unsigned)b.unseen);
        arbol_->AppendItem(raiz, texto, -1, -1, new NodoDatos(cuenta_, b.name));
      }
      arbol_->Expand(raiz);
      wxString aviso = wxString::Format("%d carpetas", (int)cajas_.size());
      Avisar(aviso);
      FolderSet fs = resolveFolders(cajas_);
      carpeta_ = fs.inbox.empty() ? (cajas_.empty() ? "INBOX" : cajas_[0].name) : fs.inbox;
      CargarMensajes();
    });
  }).detach();
}

void Ventana::CargarMensajes() {
  if (carpeta_.empty() || cuenta_ < 0 || cuenta_ >= (int)cfg_.accounts.size()) return;
  Ocupado(true, "Buscando mensajes...");
  Account acct = cfg_.accounts[(size_t)cuenta_];
  std::string carpeta = carpeta_;
  int gen = ++generacion_;
  std::thread([this, acct, carpeta, gen]() {
    MailService svc(acct);
    std::vector<MessageSummary> lista;
    std::string err;
    bool ok = svc.loadMessages(carpeta, 300, lista, err);
    wxString error = aWx(err);
    wxTheApp->CallAfter([this, ok, lista, error, gen]() {
      if (!vivo_ || gen != generacion_) return;
      Ocupado(false, "");
      if (!ok) {
        wxMessageBox("No se pudieron leer los mensajes.\r\n\r\n" + error, "OL Producciones",
                     wxOK | wxICON_ERROR, this);
        Avisar("No se pudieron leer los mensajes.");
        return;
      }
      mensajes_ = lista;
      cache_.clear();
      LlenarLista();
    });
  }).detach();
}

void Ventana::LlenarLista() {
  lista_->DeleteAllItems();
  for (size_t i = 0; i < mensajes_.size(); i++) {
    const MessageSummary& m = mensajes_[i];
    wxString de = aWx(m.fromName.empty() ? m.fromAddr : m.fromName);
    if (de.empty()) de = "(desconocido)";
    wxString asunto = aWx(m.subject);
    if (m.hasAttachments) asunto += " [adjunto]";
    long fila = lista_->InsertItem((long)i, de);
    lista_->SetItem(fila, 1, asunto);
    lista_->SetItem(fila, 2, aWx(formatDateLocal(m.date, false)));
    lista_->SetItem(fila, 3, m.seen ? "Leído" : "Sin leer");
  }
  Avisar(wxString::Format("%d mensajes en la lista", (int)mensajes_.size()));
  SetStatusText(wxString::Format("%d mensajes", (int)mensajes_.size()), 1);
  wxString donde;
  if (cuenta_ >= 0 && cuenta_ < (int)cfg_.accounts.size())
    donde = aWx(cfg_.accounts[(size_t)cuenta_].email);
  SetStatusText(donde + " / " + aWx(nombreCarpeta(carpeta_)), 2);
  if (!mensajes_.empty()) {
    lista_->SetItemState(0, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                         wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
    MostrarVistaPrevia(false);
  } else {
    lectura_->ChangeValue("");
  }
}

void Ventana::MostrarVistaPrevia(bool marcarLeido) {
  long fila = lista_->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
  if (fila < 0 || fila >= (long)mensajes_.size()) return;
  const MessageSummary& m = mensajes_[(size_t)fila];
  std::string clave = std::to_string(cuenta_) + "|" + carpeta_ + "|" + std::to_string(m.uid);
  auto it = cache_.find(clave);
  if (it != cache_.end()) {
    actual_ = it->second;
    wxString texto = "De: " + aWx(actual_.info.fromName.empty() ? actual_.info.fromAddr
                                                                : actual_.info.fromName) +
                     "\r\nAsunto: " + aWx(actual_.info.subject) + "\r\n\r\n" +
                     aWx(actual_.bodyText);
    lectura_->ChangeValue(texto);
    lectura_->SetInsertionPoint(0);
    lectura_->ShowPosition(0);
    return;
  }
  if (marcarLeido)
    Ocupado(true, "Abriendo el mensaje...");
  else
    Avisar("Cargando la vista previa...");
  Account acct = cfg_.accounts[(size_t)cuenta_];
  std::string carpeta = carpeta_;
  uint32_t uid = m.uid;
  int gen = generacion_;
  std::thread([this, acct, carpeta, uid, gen, clave, marcarLeido]() {
    MailService svc(acct);
    FullMessage lleno;
    std::string err;
    bool ok = svc.loadMessage(carpeta, uid, lleno, err);
    wxString error = aWx(err);
    wxTheApp->CallAfter([this, ok, lleno, error, uid, gen, clave, marcarLeido]() {
      if (!vivo_ || gen != generacion_) return;
      Ocupado(false, "");
      if (!ok) {
        if (marcarLeido)
          wxMessageBox("No se pudo abrir el mensaje.\r\n\r\n" + error, "OL Producciones",
                       wxOK | wxICON_ERROR, this);
        return;
      }
      cache_[clave] = lleno;
      long fila = lista_->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
      if (fila < 0 || fila >= (long)mensajes_.size() || mensajes_[(size_t)fila].uid != uid) return;
      actual_ = lleno;
      wxString texto = "De: " + aWx(lleno.info.fromName.empty() ? lleno.info.fromAddr
                                                                : lleno.info.fromName) +
                       "\r\nAsunto: " + aWx(lleno.info.subject) + "\r\n\r\n" + aWx(lleno.bodyText);
      lectura_->ChangeValue(texto);
      lectura_->SetInsertionPoint(0);
      lectura_->ShowPosition(0);
      if (marcarLeido && !mensajes_[(size_t)fila].seen) {
        mensajes_[(size_t)fila].seen = true;
        lista_->SetItem(fila, 3, "Leído");
        Account cuenta = cfg_.accounts[(size_t)cuenta_];
        std::string carpeta = carpeta_;
        std::thread([cuenta, carpeta, uid]() {
          MailService svc(cuenta);
          std::string err;
          svc.markSeen(carpeta, uid, true, err);
        }).detach();
      }
    });
  }).detach();
}

void Ventana::AlSeleccionArbol(wxTreeEvent& evento) {
  wxTreeItemId item = evento.GetItem();
  NodoDatos* datos = item.IsOk() ? static_cast<NodoDatos*>(arbol_->GetItemData(item)) : nullptr;
  if (!datos) return;
  if (datos->carpeta.empty()) {
    if (datos->cuenta != cuenta_ || cajas_.empty()) CargarCarpetas(datos->cuenta);
    return;
  }
  cuenta_ = datos->cuenta;
  carpeta_ = datos->carpeta;
  CargarMensajes();
}

void Ventana::AlSeleccionar(wxListEvent&) { MostrarVistaPrevia(false); }

void Ventana::AlActivar(wxListEvent&) {
  MostrarVistaPrevia(true);
  lectura_->SetFocus();
  Avisar("Mensaje abierto.");
}

void Ventana::AlTecla(wxKeyEvent& evento) {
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
  int siguiente = indice < 0 ? 0 : (atras ? (indice + 2) % 3 : (indice + 1) % 3);
  Enfocar(orden[siguiente], nombres[siguiente]);
}

void Ventana::Enfocar(wxWindow* destino, const wxString& nombre) {
  if (!destino) return;
  destino->SetFocus();
  Avisar(nombre);
}

void Ventana::AlComando(wxCommandEvent& evento) {
  switch (evento.GetId()) {
    case ID_SALIR:
      Close(true);
      break;
    case ID_CUENTAS: {
      DialogoCuentas dlg(this, cfg_);
      dlg.ShowModal();
      CargarCuentas();
      break;
    }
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
      CargarMensajes();
      break;
    case ID_NUEVO:
    case ID_RESPONDER:
    case ID_REENVIAR:
    case ID_ELIMINAR:
    case ID_BUSCAR:
    case ID_AYUDA:
      Avisar("Todavía no está en esta versión.");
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
