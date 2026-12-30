# OL Producciones: gestor de correo

Gestor de correo de escritorio para Windows, hecho para usarse con lector de pantalla
(NVDA) y solo con el teclado. Es una app aparte de la app de radios: se instala en su
propia carpeta y tiene su propio ejecutable e instalador, así que las dos pueden estar
instaladas a la vez sin pisarse.

## Que hace

- Lee y contesta correo de varias cuentas a la vez, cada una con su carpeta.
- Carpetas del servidor (entrada, enviados, borradores, papelera) con cuántos mensajes
  sin leer tiene cada una.
- Abre el mensaje completo, con los adjuntos a la vista y la opción de guardarlos.
- Escribe mensajes nuevos, responde y reenvia, con adjuntos.
- Guarda borradores en el servidor (no en la computadora).
- Busca por texto, remitente, asunto, fecha y "solo los no leídos".
- Marca como leído o no leído, y elimina mandando a la papelera del servidor.
- Se conecta de verdad por IMAP y SMTP, con cifrado TLS.

## Como se maneja (teclado)

- `Tab` y `Mayus+Tab`: pasa de las carpetas a la lista de mensajes.
- Flechas: se mueve por la lista sin abrir nada. `Enter`: abre el mensaje que elijas, en su
  propia ventana. `Esc`: cierra esa ventana.
- `F5`: actualiza. `F6`: va a la lista de mensajes. `F1`: esta ayuda dentro del programa.
- `Ctrl+N`: mensaje nuevo. `Ctrl+R`: responder. `Ctrl+Mayus+R`: reenviar.
- `Ctrl+F`: buscar. `Ctrl+J`: ver y guardar adjuntos. `Supr`: eliminar.
- En la ventana del mensaje: `Tab` recorre los campos y el boton Enviar envía.

## La primera vez

El programa se instala sin ninguna cuenta. Abra **Archivo > Cuentas de correo**, pulse
**Nuevo** y escriba su dirección: el programa completa solo los servidores y lo único que
queda por escribir es la contraseña. Después pulse **Guardar**; el botón **Probar conexión**
dice si entró bien. Para contacto@ y programas@ los servidores quedan como
`mail.olproducciones.com`, puerto 993 con SSL para la entrada y 465 con SSL para la salida.

En **Gmail** no sirve la contraseña normal: hay que crear una contraseña de aplicación en
<https://myaccount.google.com/apppasswords> y poner esa en el campo de la contraseña. El
programa avisa cuando Gmail rechaza el acceso por ese motivo.

Las contraseñas se guardan cifradas con la protección de Windows (DPAPI), atadas a la
cuenta de usuario de la computadora, en `%APPDATA%\OL Producciones Correo\cuentas.ini`.

## Actualizaciones

El programa busca actualizaciones solo, una vez al día, al abrirse. Si hay una versión nueva la
descarga, comprueba la firma y el SHA-256 contra lo que publicó OL Producciones y recién entonces
pregunta si la instala: al aceptar se cierra, se actualiza y se vuelve a abrir solo. Si algo no
cuadra, no instala nada y el programa sigue funcionando como estaba. También se puede pedir a mano
en **Ayuda > Buscar actualizaciones**.

Las cuentas y las contraseñas guardadas no se tocan al actualizar: viven en
`%APPDATA%\OL Producciones Correo\cuentas.ini`, fuera de la carpeta del programa, así que
instalar una versión encima de otra conserva todo.

## Como esta hecho

- C++17, sin dependencias externas en Windows: interfaz Win32 nativa (arbol, lista,
  caja de texto y menús estándar, que es lo que el lector de pantalla lee bien) y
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
que además deja el instalador y una captura de la ventana como resultados.

## Pruebas contra servidores reales

`correo_tests` acepta estas variables de entorno para probar con una cuenta de verdad:

```
CORREO_IMAP_HOST, CORREO_IMAP_PORT, CORREO_IMAP_TLS
CORREO_SMTP_HOST, CORREO_SMTP_PORT, CORREO_SMTP_TLS, CORREO_SMTP_STARTTLS
CORREO_USER, CORREO_PASS_FILE (archivo con la contrasena)
CORREO_LIVE_TLS=1 (solo el saludo cifrado, sin cuenta)
CORREO_LIVE_SEND=1 (manda un mensaje a la propia cuenta y lo vuelve a leer)
```

## Licencia

Este proyecto es propiedad de OL Producciones. OL Producciones y Ol Producciones son la misma empresa; a los efectos de esta licencia, las dos grafías se refieren al mismo titular. Todos los derechos reservados.

No se permite publicar, copiar, distribuir, modificar ni usar con fines comerciales sin permiso previo y por escrito de OL Producciones. El texto completo, en español y en inglés, está en [LICENSE](LICENSE).
