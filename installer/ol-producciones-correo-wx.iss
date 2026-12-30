; Instalador de OL Producciones, gestor de correo con interfaz wxWidgets (Windows)
; Se compila con Inno Setup 6: ISCC.exe installer\ol-producciones-correo-wx.iss

#define AppVisibleName "OL Producciones"
#define AppVersion "1.1.3"
#define ExeName "OLProduccionesCorreoWx.exe"
#define BuildDir "..\build-wx\Release"

[Setup]
; Identificador propio de la version de prueba con wxWidgets: no pisa la que ya
; esta instalada, asi se pueden tener las dos a la vez mientras se prueba.
AppId={{A7C3E1D9-5B42-4F6E-9C11-8D2B4A6F0E53}
AppName={#AppVisibleName}
AppVersion={#AppVersion}
AppVerName={#AppVisibleName} - correo {#AppVersion} (wxWidgets)
AppPublisher=OL Producciones
DefaultDirName={autopf}\OL Producciones Correo wx
DefaultGroupName=OL Producciones
DisableProgramGroupPage=yes
; La licencia unica de OL Producciones se muestra y hay que aceptarla.
LicenseFile=..\LICENSE
OutputDir=..\dist-wx
OutputBaseFilename=OLProduccionesCorreoWx-Setup-{#AppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesInstallIn64BitMode=x64compatible
ArchitecturesAllowed=x64compatible
UninstallDisplayName={#AppVisibleName} correo (wxWidgets)
DisableWelcomePage=no
SetupLogging=yes

[Languages]
Name: "espanol"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "Crear un acceso directo en el escritorio"; GroupDescription: "Accesos directos:"; Flags: unchecked

[Files]
Source: "{#BuildDir}\{#ExeName}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; DestName: "LEEME.md"; Flags: ignoreversion

[Icons]
Name: "{group}\{#AppVisibleName} (correo wx)"; Filename: "{app}\{#ExeName}"
Name: "{group}\Desinstalar {#AppVisibleName} correo wx"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppVisibleName} (correo wx)"; Filename: "{app}\{#ExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#ExeName}"; Description: "Abrir {#AppVisibleName} correo"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{app}\cache"
