# Canal de actualizaciones

Como se publica una version nueva del gestor de correo y como la comprueba el programa.

## Que archivos forman el canal

Dos archivos, siempre juntos y con el mismo nombre:

- `actualizaciones.json`: dice la version, la direccion del instalador, su tamano y su SHA-256.
- `actualizaciones.json.sig`: la firma de ese mismo archivo (RSA-2048/3072 con SHA-256, en base64).

El programa los baja de:

```
https://github.com/djanalu2016-bit/ol-producciones-correo/releases/latest/download/actualizaciones.json
https://github.com/djanalu2016-bit/ol-producciones-correo/releases/latest/download/actualizaciones.json.sig
```

Los tres archivos (los dos anteriores y el instalador `.exe`) se suben como adjuntos de la
version publicada en el repositorio. La direccion `releases/latest/download/...` siempre apunta a
la ultima version publicada, asi que el programa no cambia de direccion nunca.

## Que comprueba el programa, en este orden

1. Baja el `.json` y el `.sig` por HTTPS (no acepta `http://`).
2. Comprueba la firma sobre los bytes tal cual llegaron, con la clave publica que va dentro del
   programa. Si la firma no vale, se descarta todo y no se sigue.
3. Recien entonces lee el contenido: version, direccion, SHA-256 y tamano.
4. Exige que la direccion del instalador sea HTTPS y del mismo servidor que el `.json`.
5. Si la version no es mayor que la instalada, no hace nada.
6. Baja el instalador y calcula su SHA-256 mientras escribe. Si no coincide con el publicado, o
   el tamano no es el mismo, borra el archivo y no ejecuta nada.
7. Solo entonces ofrece instalar. Al aceptar, lanza el instalador en silencio
   (`/SILENT /CLOSEAPPLICATIONS /NORESTART`) y el programa se cierra; el instalador lo vuelve a
   abrir al terminar.

Ningun paso se puede saltar. Si algo falla, el programa sigue como estaba y deja una linea en
`%APPDATA%\OL Producciones Correo\actualizaciones.log`.

## Como se publica una version nueva

1. Compilar y esperar el flujo de Windows en verde (pruebas, accesibilidad, instalador).
2. Bajar el instalador del flujo y calcular su SHA-256:

   ```
   sha256sum OLProduccionesCorreo-Setup-1.2.0.exe
   ```

3. Generar y firmar el archivo de actualizaciones:

   ```
   tools/make-manifest.sh 1.2.0 dist/OLProduccionesCorreo-Setup-1.2.0.exe \
       /ruta/a/actualizaciones.pem
   ```

   Deja `actualizaciones.json` y `actualizaciones.json.sig` en el directorio actual.

4. Publicar una version nueva en el repositorio con los tres archivos adjuntos:
   `actualizaciones.json`, `actualizaciones.json.sig` y el instalador.
5. Comprobar el canal publicado, sin instalar nada:

   ```
   CORREO_LIVE_UPDATE=1 correo_tests.exe canal_en_vivo
   ```

   Esa prueba baja el canal real, comprueba la firma, descarga el instalador y verifica su
   SHA-256. Si pasa, cualquier programa instalado con una version anterior vera la nueva.

## La clave privada

La clave privada **no** esta en el repositorio. Solo sirve para firmar y vive fuera:

- Ruta actual: `/home/sandbox/claves/actualizaciones.pem` (permisos 600), en el equipo de trabajo.
- La clave publica que va dentro del programa esta en `src/core/update_pubkey.cpp`.
- Si se pierde la privada, hay que generar un par nuevo, publicar una version con la clave nueva
  embebida y entregarla a mano una vez (el programa viejo no puede validar la firma nueva).

Para ver la huella de la clave publicada:

```
openssl rsa -pubin -inform DER -in actualizaciones.pub.der -noout -fingerprint -sha256
```
