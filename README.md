# OL Producciones: gestor de correo

Gestor de correo de escritorio para Windows, hecho para usarse con lector de pantalla
(NVDA) y solo con el teclado. Es una app aparte de la app de radios: se instala en su
propia carpeta y tiene su propio ejecutable e instalador, asi que las dos pueden estar
instaladas a la vez sin pisarse.

## Que hace

- Lee y contesta correo de varias cuentas a la vez, cada una con su carpeta.
- Carpetas del servidor (entrada, enviados, borradores, papelera) con cuantos mensajes
  sin leer tiene cada una.
- Abre el mensaje completo, con los adjuntos a la vista y la opcion de guardarlos.
- Escribe mensajes nuevos, responde y reenvia, con adjuntos.
- Guarda borradores en el servidor (no en la computadora).
- Busca por texto, remitente, asunto, fecha y "solo los no leidos".
- Marca como leido o no leido, y elimina mandando a la papelera del servidor.
- Se conecta de verdad por IMAP y SMTP, con cifrado TLS.

## Como se maneja (teclado)

- `Tab` y `Mayus+Tab`: pasa de las carpetas a la lista de mensajes y a la lectura.
- Flechas: se mueve por la lista. `Enter`: abre el mensaje.
- `F5`: actualiza. `F6`: va a la lista de mensajes. `F1`: esta ayuda dentro del programa.
- `Ctrl+N`: mensaje nuevo. `Ctrl+R`: responder. `Ctrl+Mayus+R`: reenviar.
- `Ctrl+F`: buscar. `Ctrl+J`: ver y guardar adjuntos. `Supr`: eliminar.
- En la ventana del mensaje: `Tab` recorre los campos y el boton Enviar envia.

## Cuentas

Se agregan en **Archivo > Cuentas de correo**. Para las cuentas de las emisoras
(contacto@ y programas@) el servidor es `mail.olproducciones.com`, entrada en el puerto
993 con SSL y salida en el 465 con SSL.

En **Gmail** no sirve la contrasena normal: hay que crear una contrasena de aplicacion en
<https://myaccount.google.com/apppasswords> y poner esa en el campo de la contrasena. El
programa avisa cuando Gmail rechaza el acceso por ese motivo.

Las contrasenas se guardan cifradas con la proteccion de Windows (DPAPI), atadas a la
cuenta de usuario de la computadora, en `%APPDATA%\OL Producciones Correo\cuentas.ini`.

## Como esta hecho

- C++17, sin dependencias externas en Windows: interfaz Win32 nativa (arbol, lista,
  caja de texto y menus estandar, que es lo que el lector de pantalla lee bien) y
  cifrado TLS con Schannel, el del propio Windows.
- Cliente IMAP y SMTP propios: `src/core/imap.cpp`, `src/core/smtp.cpp`.
- Lectura y armado de mensajes MIME (adjuntos, acentos, HTML a texto): `src/core/message.cpp`.
- Pruebas: `tests/`. Hay pruebas de las codificaciones, del armado y lectura de mensajes,
  del protocolo contra un servidor IMAP y SMTP simulado en local, y pruebas contra
  servidores reales que se activan con variables de entorno.

## Compilar

En Windows, con Visual Studio (herramientas de C++) y CMake:

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

El instalador se arma con Inno Setup 6:

```
"C:\Program Files (x86)\Inno Setup 6\ISCC.exe" installer\ol-producciones-correo.iss
```

Todo esto corre solo en GitHub Actions en cada cambio (`.github/workflows/windows.yml`),
que ademas deja el instalador y una captura de la ventana como resultados.

## Pruebas contra servidores reales

`correo_tests` acepta estas variables de entorno para probar con una cuenta de verdad:

```
CORREO_IMAP_HOST, CORREO_IMAP_PORT, CORREO_IMAP_TLS
CORREO_SMTP_HOST, CORREO_SMTP_PORT, CORREO_SMTP_TLS, CORREO_SMTP_STARTTLS
CORREO_USER, CORREO_PASS_FILE (archivo con la contrasena)
CORREO_LIVE_TLS=1 (solo el saludo cifrado, sin cuenta)
CORREO_LIVE_SEND=1 (manda un mensaje a la propia cuenta y lo vuelve a leer)
```
