# Compilaciones en GitHub Actions

Dos repos, dos pipelines:

| Repo | Workflow | Qué hace |
| --- | --- | --- |
| `rsanjuan87/FUP` | `.github/workflows/ci.yml` | En cada push a `main` y en cada PR hacia `main` (nada más la lanza, ni otras ramas ni a mano): comprueba las reglas OTP, compila el APK, compila y empaqueta `FUP.app`, y comprueba el submódulo |
| `rsanjuan87/FUP` | `.github/workflows/release.yml` | Con un tag `vX.Y.Z` (o a mano): APK firmado, `FUP.app` firmada, `otp_rules.json`, `SHA256SUMS`, y publica el release |
| `rsanjuan87/scrcpy` (fork) | `.github/workflows/fup_tools.yml` | Compila y publica `fup-tools-X.Y.Z` (cliente scrcpy por plataforma, servidor, manifiesto). Ver `docs/tools_release.md` |

## El fork de scrcpy como submódulo

`app/scrcpy` es un submódulo de `https://github.com/rsanjuan87/scrcpy` (rama `main`). FUP no lo
compila: el desktop descarga las herramientas ya construidas (`app/tools_manifest.json`). El
submódulo fija **qué commit del fork corresponde a esta versión de FUP**, para que el código de los
parches del servidor y el release `fup-tools-*` salgan de la misma fuente.

```sh
git clone --recurse-submodules https://github.com/rsanjuan87/FUP    # clon nuevo
git submodule update --init --depth 1 app/scrcpy                    # clon que ya existe
git submodule update --remote app/scrcpy                            # subir el pin al último main del fork
git add app/scrcpy && git commit -m "chore: bump scrcpy fork"       # y registrar el cambio
```

CI (`scrcpy-submodule` en `ci.yml`, y `meta` en `release.yml`) falla si el pin apunta a un commit que
no está en `main` del fork (por ejemplo, un commit local sin subir).

Orden para cambiar scrcpy: cambia y sube el fork, corta su release (`fup-tools-X.Y.Z`),
actualiza `app/tools_manifest.json` (`tools/make_tools_manifest.py`) y sube el pin del submódulo en el
mismo commit de FUP.

## Cortar un release de FUP

1. Sube `versionCode` (y `versionName` si toca) en `server/app/build.gradle.kts`. `VERSION` en
   `app/FUP.pro` tiene que coincidir con `versionName`. Súbelo siempre que cambie el APK: el
   desktop solo actualiza un teléfono cuya app tenga un `versionCode` menor.
2. Asegúrate de que el release `fup-tools-*` que cita `app/tools_manifest.json` existe en el fork
   (si no, el release de FUP se rechaza: los usuarios no podrían descargar adb ni scrcpy).
3. Deja `main` como quieres publicarlo y crea el tag:

   ```sh
   git switch main && git pull --ff-only
   git tag v1.1.0 && git push origin v1.1.0
   ```

   Para ensayar sin publicar: Actions, "Release", "Run workflow", sin marcar `publish`. Los archivos
   quedan como artifact `fup-release-assets`.
4. El workflow comprueba coherencia (tag, versiones, release de herramientas, submódulo), compila,
   y publica el release con: `fup.apk`, `FUP-macos.zip`, `FUP-macos.dmg`, `otp_rules.json` y
   `SHA256SUMS`.

`otp_rules.json` se adjunta a cada release porque los desktops instalados lo descargan de
`releases/latest/download/otp_rules.json` (ver `app/otp_rules_updater.cpp`). Antes de publicar,
valida un archivo con el verificador:

```sh
mkdir -p /tmp/orc && cd /tmp/orc && qmake /ruta/FUP/tools/otp_rules_check/otp_rules_check.pro && make
./otp_rules_check /ruta/otp_rules.json       # sin argumento: las reglas del checkout
```

## Secretos del repo (Settings, Secrets and variables, Actions)

Sin ellos el workflow sigue funcionando para ensayos, pero **no publica** un APK sin la clave de
release, y la app de macOS sale firmada ad hoc (macOS avisa al abrirla).

| Secreto | Contenido |
| --- | --- |
| `FUP_KEYSTORE_BASE64` | El keystore de release en base64: `base64 -i fup-release.jks \| pbcopy` |
| `FUP_KEYSTORE_PASSWORD` | Contraseña del keystore |
| `FUP_KEY_ALIAS` | Alias de la clave |
| `FUP_KEY_PASSWORD` | Contraseña de la clave |
| `APPLE_CERT_P12_BASE64` | Certificado "Developer ID Application" exportado como `.p12`, en base64 |
| `APPLE_CERT_PASSWORD` | Contraseña de ese `.p12` |
| `APPLE_SIGN_IDENTITY` | Nombre de la identidad, p. ej. `Developer ID Application: Nombre (TEAMID)` |

La clave del APK debe ser **la misma** con la que se firmaron los APK ya instalados: Android rechaza
actualizar con otra clave y el desktop no desinstala. Las claves reales no se guardan en el repo
(`/key` está en `.gitignore`).

## Qué no cubre todavía

- **Notarización de macOS.** `tools/package_macos.sh` firma pero no notariza. Hace falta ID de Apple,
  equipo y contraseña de app (`xcrun notarytool`) y un paso `stapler`.
- **Windows y Linux.** El desktop solo se ha ejercitado en macOS (ver `CLAUDE.md`), así que no hay
  jobs para esas plataformas. Los clientes scrcpy para ellas sí los construye el fork.
- **Intel.** `macos-latest` es Apple silicon: el release de macOS es arm64.
- **Qt 5.** Se instala con Homebrew `qt@5`, deprecado y deshabilitado el 2027-05-19 (ver
  `docs/qt6_evaluation.md`).
