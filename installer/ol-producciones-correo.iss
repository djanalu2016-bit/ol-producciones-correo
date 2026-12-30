; Instalador de Ol Producciones, gestor de correo (Windows)
; Se compila con Inno Setup 6: ISCC.exe installer\ol-producciones-correo.iss

#define AppVisibleName "Ol Producciones"
#define AppVersion "1.1.7"
#define ExeName "OLProduccionesCorreo.exe"
#define BuildDir "..\build\Release"

[Setup]
; Página de licencia de Ol Producciones: se muestra y hay que aceptarla para instalar.
LicenseFile=..\LICENSE
; Identificador propio: no choca con la app de radios, que tambien se llama Ol Producciones.
AppId={{6F1B7C42-93AE-4D57-8B0E-2A5D7C93E1B4}
AppName={#AppVisibleName}
AppVersion={#AppVersion}
AppVerName={#AppVisibleName} - correo {#AppVersion}
AppPublisher=Ol Producciones
DefaultDirName={autopf}\Ol Producciones Correo
; La carpeta cambia de nombre: no se reusa la anterior, se limpia abajo.
UsePreviousAppDir=no
; El grupo del menu Inicio tambien cambia de nombre.
UsePreviousGroup=no
DefaultGroupName=Ol Producciones
DisableProgramGroupPage=yes
OutputDir=..\dist
OutputBaseFilename=OLProduccionesCorreo-Setup-{#AppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
UninstallDisplayIcon={app}\{#ExeName}
UninstallDisplayName={#AppVisibleName} - correo
; Al actualizar encima de otra version no se toca la configuracion del usuario
; (vive en %APPDATA%, fuera de la carpeta del programa).
CloseApplications=yes
RestartApplications=no
ArchitecturesInstallIn64BitMode=x64compatible
ArchitecturesAllowed=x64compatible

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "Crear un acceso directo en el escritorio"; Flags: unchecked

[Files]
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "licencia.txt"; Flags: ignoreversion
Source: "{#BuildDir}\{#ExeName}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; DestName: "LEAME.md"; Flags: ignoreversion

[InstallDelete]
; La version anterior se instalaba en "OL Producciones Correo". Se borra para que
; no queden dos programas instalados ni el actualizador se confunda.
Type: filesandordirs; Name: "{autopf}\OL Producciones Correo"
Type: files; Name: "{commonprograms}\OL Producciones\OL Producciones (correo).lnk"
Type: files; Name: "{commonprograms}\OL Producciones\Desinstalar OL Producciones (correo).lnk"
Type: filesandordirs; Name: "{userprograms}\OL Producciones"
Type: files; Name: "{autodesktop}\OL Producciones (correo).lnk"

[Icons]
Name: "{group}\Ol Producciones (correo)"; Filename: "{app}\{#ExeName}"
Name: "{group}\Desinstalar Ol Producciones (correo)"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Ol Producciones (correo)"; Filename: "{app}\{#ExeName}"; Tasks: desktopicon

[Run]
; Instalacion normal: el asistente ofrece abrir el programa al terminar.
Filename: "{app}\{#ExeName}"; Description: "Abrir {#AppVisibleName}"; Flags: nowait postinstall skipifsilent
; Actualizacion automatica: se instala en silencio y el programa se vuelve a abrir solo.
Filename: "{app}\{#ExeName}"; Flags: nowait; Check: WizardSilent
