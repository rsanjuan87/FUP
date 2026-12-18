# Herramientas descargables: cómo publicar un release

> El fork está en este repo como submódulo `app/scrcpy` y los pipelines de ambos repos están
> descritos en `docs/ci.md`.

FUP no lleva adb ni scrcpy dentro de `FUP.app`. En el primer arranque descarga:

| Herramienta | Origen | Qué es |
| --- | --- | --- |
| `adb` | Google (`dl.google.com`, platform-tools, URL versionada) | zip con `platform-tools/adb` |
| `scrcpy` (cliente) | nuestro fork `rsanjuan87/scrcpy`, release `fup-tools-X.Y.Z` | un archivo por plataforma, con todo enlazado |
| `scrcpy-server` | el mismo release | un solo archivo, con nuestros parches |

Qué descargar y con qué SHA-256 lo dice `tools_manifest.json` (esquema 1). El mismo archivo vive en
tres sitios:

1. `app/tools_manifest.json`: copia embebida en el binario (recurso `:/tools_manifest.json`). Es la
   que manda si no hay red o si el manifiesto remoto no pasa la validación.
2. Asset `tools_manifest.json` del release del fork: lo usa la comprobación automática de
   actualizaciones (`https://github.com/rsanjuan87/scrcpy/releases/latest/download/tools_manifest.json`).
3. Lo genera `tools/make_tools_manifest.py`, y el workflow del fork usa una copia idéntica
   (`release/fup_make_tools_manifest.py` en el fork). Si cambias uno, copia el otro:
   `cmp tools/make_tools_manifest.py ~/Projects/contrib/scrcpy/release/fup_make_tools_manifest.py`.

## Regla de versiones

- **Cliente y servidor deben ser la misma versión de scrcpy.** scrcpy rechaza un servidor distinto
  del suyo. El workflow lo comprueba (`meson.build` contra `server/build.gradle`, y
  `release/fup_check_server.sh` mira la versión dentro del servidor) y `make_tools_manifest.py`
  falla si los archivos del release no coinciden. En el manifiesto, `scrcpy.version` y
  `scrcpy-server.version` son iguales.
- **Nombre del release: `fup-tools-X.Y.Z`.** `X.Y` es la versión de scrcpy sobre la que está el
  fork (hoy `5.1`) y `Z` cuenta nuestros releases sobre esa base:
  - Cambió un parche nuestro, el pipeline o hay que recompilar: sube `Z` (`5.1.1` a `5.1.2`).
  - Entró un scrcpy nuevo de upstream (`5.2`): vuelve a `Z=1` (`fup-tools-5.2.1`).
  - Solo cambia el pin de adb: sube `Z`, el cliente y el servidor se recompilan igual.
- Los archivos del cliente se llaman `scrcpy-<so>-<arch>-v<scrcpy>` y llevan una carpeta raíz del
  mismo nombre, con `scrcpy` (o `scrcpy.exe`) y `scrcpy-server` al lado. Esa ruta es el campo `binary`.
- Mientras exista un solo tipo de release en el fork, `releases/latest` apunta siempre al último
  `fup-tools-*`. No publiques en el fork otros releases (por ejemplo tags `v5.x` de upstream) o
  `latest` dejará de dar el manifiesto.

## Qué hay en el fork (rama `ci/fup-tools`, después `main`)

| Archivo | Para qué |
| --- | --- |
| `.github/workflows/fup_tools.yml` | Compila y publica. Se lanza con un tag `fup-tools-*` o a mano (`workflow_dispatch`) |
| `release/fup_package_client.sh` | Envoltorio de `package_client.sh` que quita adb del archivo |
| `release/fup_check_macos_client.sh` | Comprueba que el cliente de macOS solo enlaza librerías del sistema y arranca con entorno limpio |
| `release/fup_check_server.sh` | Comprueba versión y parches dentro de `scrcpy-server` |
| `release/fup_make_tools_manifest.py` | Copia de `tools/make_tools_manifest.py` |

Los scripts de upstream (`release/build_*.sh`, `app/deps/*`) no se tocan.

## Cortar un release (camino normal, con CI)

1. En el fork, deja `main` como quieres publicarlo (parches del servidor, versión en `meson.build` y
   `server/build.gradle` iguales). Elige el tag según la regla de arriba.
2. Crea el tag sobre ese commit y súbelo:

   ```sh
   cd ~/Projects/contrib/scrcpy
   git switch main && git pull --ff-only
   git tag fup-tools-5.1.1
   git push origin fup-tools-5.1.1
   ```

   Para ensayar sin publicar: Actions, "FUP tools", "Run workflow", dejando `publish` sin marcar.
   Los archivos quedan como artifact `fup-tools-release-assets` de esa ejecución.
3. El workflow compila el servidor, los cuatro clientes (macOS arm64, macOS x64, Linux x64,
   Windows x64), comprueba cada uno, calcula `SHA256SUMS`, genera `tools_manifest.json` (con los
   pines de adb) y crea el release con todos esos archivos.
4. Revisa el release publicado:

   ```sh
   mkdir -p ~/fup_release_check && cd ~/fup_release_check
   gh release download fup-tools-5.1.1 --repo rsanjuan87/scrcpy
   shasum -a 256 -c SHA256SUMS            # todos OK
   cat tools_manifest.json                # url, sha256 y versiones coherentes
   ```

   Los `sha256` de `tools_manifest.json` tienen que ser los de `SHA256SUMS` (los de adb vienen
   fijados en el script y el workflow los verifica contra Google).
5. Copia el manifiesto al repositorio de FUP y recompila:

   ```sh
   cp ~/fup_release_check/tools_manifest.json ~/Projects/FUP/app/tools_manifest.json
   tools/package_macos.sh          # valida el manifiesto, empaqueta
   ```

   Después de publicar, `FUP_TOOLS_CHECK_URLS=1 tools/package_macos.sh` hace además un HEAD a cada
   URL del manifiesto.
6. Un FUP ya instalado recoge el release nuevo por la comprobación automática de actualizaciones
   (manifiesto remoto). Una versión nueva de FUP trae el manifiesto actualizado embebido.

### Primer release con artefactos locales (solo macOS arm64)

Mientras el workflow no se haya ejecutado nunca, el único cliente verificado de verdad es el de
macOS arm64 compilado en una Mac con Apple silicon. Se puede publicar un release inicial solo con
esos archivos (y el servidor compilado con `build_without_gradle.sh`):

```sh
cd ~/Projects/FUP
python3 -I tools/make_tools_manifest.py --release fup-tools-5.1.1 --assets-dir DIR \
    --allow-missing --fetch-adb --check-urls adb --out DIR/tools_manifest.json
(cd DIR && shasum -a 256 scrcpy-macos-aarch64-v5.1.tar.gz scrcpy-server > SHA256SUMS)
gh release create fup-tools-5.1.1 --repo rsanjuan87/scrcpy --target main \
    --title fup-tools-5.1.1 --notes "FUP tools" \
    DIR/scrcpy-macos-aarch64-v5.1.tar.gz DIR/scrcpy-server DIR/SHA256SUMS DIR/tools_manifest.json
```

Cuidado: el tar.gz lleva fechas dentro, así que **no es reproducible**. El SHA-256 del manifiesto
tiene que ser el del archivo que subes. Si más tarde el workflow publica otro release con las
cuatro plataformas, hace falta un tag nuevo (`fup-tools-5.1.2`): un release existente no se
sobrescribe. Con `--allow-missing`, el manifiesto solo trae las plataformas que existen, y la app
tiene que decir con claridad que su plataforma no tiene cliente.

## Cambiar la versión de adb

1. Elige la versión en `https://dl.google.com/android/repository/repository2-3.xml` (nodo
   `platform-tools`). Las URLs son `platform-tools_rX.Y.Z-darwin.zip`, `-linux.zip` y `-win.zip`
   (un solo zip de macOS sirve para arm64 y x64; Google no publica adb para Windows ARM).
2. Edita `ADB_VERSION` y los tres `sha256` en `tools/make_tools_manifest.py` (los de la versión
   anterior los fija también `app/deps/adb_*.sh` del fork; no hace falta tocarlos, no se usan).
3. `python3 -I tools/make_tools_manifest.py --release ... --fetch-adb` descarga los zips y falla si
   un pin no coincide. Copia el script al fork (`release/fup_make_tools_manifest.py`) y publica un
   release nuevo (`Z` + 1).

## Actualizar el fork a un scrcpy nuevo de upstream

El detalle está en `doc/fup_fork.md` del fork. Resumen:

```sh
cd ~/Projects/contrib/scrcpy
git fetch genymobile --tags
git switch -c update/vX.Y main
git rebase vX.Y            # o git merge vX.Y; nuestros cambios son del servidor
# compila el servidor y prueba redimensionar una ventana de una app espejada por encima de 1920 px
git switch main && git merge --ff-only update/vX.Y
```

Después: comprueba que `meson.build` y `server/build.gradle` dicen `X.Y`, que `release/build_*.sh`
y `app/deps/*` siguen funcionando (upstream cambia versiones de SDL, FFmpeg y adb con frecuencia),
y corta el release `fup-tools-X.Y.1`. Si upstream añade plataformas o cambia los nombres de
archivo, ajusta `CLIENT_PLATFORMS` en `make_tools_manifest.py` (y su copia).

## Compilar a mano en la Mac (lo que se verificó)

Dependencias: `meson`, `ninja`, `wget`, `automake`, `autoconf` y `libtool` (Homebrew). `nasm` solo
hace falta en Intel. Desde un worktree del fork:

```sh
MACOSX_DEPLOYMENT_TARGET=11.0 VERSION=v5.1 release/build_macos.sh aarch64
ANDROID_HOME=$HOME/Library/Android/sdk ANDROID_PLATFORM=37.0 ANDROID_BUILD_TOOLS=37.0.0 \
BUILD_DIR=<dir> server/build_without_gradle.sh      # crea <dir> antes
release/fup_check_server.sh <dir>/scrcpy-server 5.1
mkdir -p release/work/build-server/server && cp <dir>/scrcpy-server release/work/build-server/server/
VERSION=v5.1 release/fup_package_client.sh macos-aarch64 tar.gz      # sale en release/output/
tar xzf release/output/scrcpy-macos-aarch64-v5.1.tar.gz -C <otra_dir>
release/fup_check_macos_client.sh <otra_dir>/scrcpy-macos-aarch64-v5.1 5.1
```

El cliente de macOS enlaza SDL, FFmpeg, dav1d y libusb de forma estática: solo depende de
`/usr/lib` y `/System/Library` (se comprueba con `otool -L`).

## `tools/package_macos.sh`

Ya no necesita el scrcpy ni el adb de Homebrew, ni los lleva dentro. Variables nuevas:

| Variable | Efecto |
| --- | --- |
| `FUP_SKIP_TOOLS_CHECK=1` | Salta la validación de `app/tools_manifest.json` |
| `FUP_TOOLS_CHECK_URLS=1` | Además, hace HEAD a cada URL del manifiesto (hace falta red y que el release esté publicado) |

Lo que comprueba por defecto: que el manifiesto es esquema 1, que tiene `adb`, `scrcpy` para la
arquitectura de esa Mac y `scrcpy-server`, con SHA-256 de 64 caracteres y URL `https`, que
cliente y servidor tienen la misma versión, que `app/imgs.qrc` lo embebe y que dentro de `FUP.app`
no hay ningún `adb`, `scrcpy` ni `scrcpy-server`. Sigue embebiendo el APK (`FUP_APK`), `QT_PREFIX`,
`FUP_BUNDLE_PREFIX` y `FUP_MAKE_DMG` no cambian.

## Probar la descarga contra un servidor local (QA)

```sh
cd DIR            # con scrcpy-*.tar.gz, scrcpy-server y, si quieres, platform-tools_r37.0.4-darwin.zip
python3 -m http.server 8000 --bind 127.0.0.1 &
python3 -I ~/Projects/FUP/tools/make_tools_manifest.py --release fup-tools-qa \
    --local-dir DIR --base-url http://127.0.0.1:8000 --allow-missing --out DIR/tools_manifest.json
```

Si `DIR` trae el zip de adb, el manifiesto lo apunta también al servidor local; si no, usa el de
Google. La app lee el manifiesto con las variables de QA de `app/tools_manager.cpp` (`FUP_QA=1`,
`FUP_TOOLS_MANIFEST_FILE`, `FUP_TOOLS_REMOTE_MANIFEST_URL`, `FUP_TOOLS_ALLOW_LOCAL_HTTP=1`,
`FUP_DATA_DIR`); mira ese archivo por si cambiaron.

## Qué no está verificado

- El workflow nunca se ha ejecutado: solo se comprobó que el YAML es válido y los scripts tienen
  sintaxis correcta. Los clientes de macOS Intel, Linux y Windows no se han compilado ni ejecutado.
- El servidor de CI se compila con Gradle (`release/build_server.sh`); el que se probó en la Mac
  se compiló con `build_without_gradle.sh`. Las dos rutas son de upstream.
- Firma y notarización: el cliente de macOS lleva solo la firma ad hoc del enlazador. Lo que
  descarga FUP por su cuenta no recibe el atributo de cuarentena, así que Gatekeeper no lo
  bloquea, pero si cambia la forma de descargar (por ejemplo, con el navegador) habría que firmar
  con Developer ID y notarizar.
- Licencias: el cliente enlaza estáticamente FFmpeg y libusb (LGPL), SDL (zlib), dav1d (BSD) y
  scrcpy (Apache 2.0). Las dos primeras piden ofrecer el código y permitir volver a enlazar: el
  fork público con los scripts de `app/deps` lo cubre, pero hay que revisarlo antes de distribuir
  FUP, y el archivo `LICENSE` de scrcpy viaja dentro de cada cliente.
