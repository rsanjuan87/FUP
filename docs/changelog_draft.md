# Borrador de changelog: FUP 1.1.0

Cambios visibles para el usuario desde el commit `50dfd0c` (rama `fix/remove-run-as`, todavía sin hacer commit). Redactado a partir del código del árbol de trabajo (`app/`, `server/`, `tools/`) y de los documentos de diseño; el resultado de QA indicado al final es el del resumen de pruebas en emulador.

Leyenda de estado: **[emulador]** probado en el emulador Android 17; **[macOS]** compila y se ejecuta en macOS con Qt 5.15; **[sin probar]** implementado pero sin ejecutar; **[teléfono real]** pendiente de un teléfono físico; **[Win/Linux]** pendiente de Windows o Linux.

## Versión

- Versión **1.1.0**: `versionCode 2` / `versionName 1.1.0` en el APK, `VERSION = 1.1.0` en `app/FUP.pro`, identificador de paquete macOS `org.santech.FUP`.

## Añadido

### Contrato v2 (emparejamiento y canal de órdenes)

- **Emparejamiento con token por dispositivo.** El escritorio genera un token aleatorio por teléfono y se lo entrega a la aplicación con la orden `pair` por adb. Desde ese momento el teléfono lo envía en la cabecera `X-FUP-Token` en cada petición HTTP. Un teléfono con el APK anterior sigue funcionando en modo heredado (`authMode=warn`: se registra y se acepta). Tras demasiados fallos el escritorio responde `429`. [emulador]
- **`POST /hello`** y cabecera de contrato `X-FUP-Contract: 2`: el teléfono anuncia su versión y sus capacidades, y el escritorio responde con el puerto del canal de órdenes. [emulador]
- **Canal WebSocket de órdenes** en `127.0.0.1:44334` (también por `adb reverse`), con reconexión con espera creciente en el teléfono. Rechaza conexiones con cabecera `Origin` o `Host` no local, limita el tamaño de los mensajes y comprueba la conexión con ping. Lleva las órdenes del escritorio al teléfono y sus resultados, y los eventos de llamada. [emulador]
- **Reintentos del teléfono:** `/hello` se reintenta tras 5, 10, 20, 40 y 60 s (60 s repetido); los `hello` no forzados (al volver a la aplicación) van separados al menos 5 s; un cierre 4401 o 4404 del WebSocket programa exactamente un `hello`; una respuesta `paired:false` deja al teléfono en pendiente o sin emparejar y sin WebSocket. [lectura de código]
- **Compilaciones del APK:** `src/debug` incluye `DebugTools` y `TestActionReceiver` (notificación de prueba con acciones, orden `debug_post_notification`); `src/release` solo tiene un sustituto vacío, así que el APK de release no trae herramientas de depuración. [lectura de código]
- **Identidad por clave.** Cada notificación se identifica con la clave del sistema (`sbn.key`) en lugar del `NID`, que podía repetirse entre aplicaciones. Se ignoran los resúmenes de grupo y las publicaciones vacías. [emulador]

### Notificaciones

- **Ventanas emergentes propias** (`notification_popup`): tarjetas apilables en una esquina de la pantalla, con icono, nombre de la aplicación y texto. Se cierran solas, se pausan al pasar el ratón y se actualizan en el sitio cuando llega la misma notificación. Funcionan con tema claro y oscuro (colores de la paleta del sistema). [macOS]
- **Acciones en las notificaciones** desde el escritorio: botones de acción y **respuesta en línea** con campo de texto. [emulador] Cerrar la tarjeta envía `dismiss` y quita la notificación del teléfono. [emulador]
- **Pausar avisos** ("Pause notification popups"): acción marcable en el menú de la bandeja para no mostrar tarjetas. [sin probar]
- Si no hay canal WebSocket o el teléfono es heredado, el aviso sale como mensaje de la bandeja, como antes (sin botones).

### Llamadas

- **Aviso de llamada entrante** con número y nombre del contacto, y botones **Contestar**, **Rechazar** y **Colgar** desde el escritorio. [emulador con `adb emu gsm`]
- **Permisos de llamadas:** al conectarse un teléfono con soporte de llamadas, FUP muestra un diálogo que explica los permisos (`READ_PHONE_STATE`, `READ_CALL_LOG`, `READ_CONTACTS`, `ANSWER_PHONE_CALLS`) y los concede por USB con `pm grant`. Después de conceder, FUP envía la orden `connect` para que la aplicación los aplique. [emulador]
- **Escuchar la llamada (experimental, desactivado por defecto):** botón "Listen (experimental)" que reproduce el audio de la llamada del teléfono en el ordenador con scrcpy (`--audio-source=voice-call-downlink`). Se activa con el ajuste `calls/listenExperimental`. **Solo un sentido**: tu micrófono no llega a la llamada. [sin probar] [teléfono real]

### Estado del emparejamiento

- **Indicador de estado del dispositivo** en la ventana principal ("Connected", "Paired, reconnecting...", "Pairing...", "Not paired") con acciones **Pair this phone**, **Pair again** (vuelve a enviar el token actual) y **Unpair**. "Unpair" envía primero la orden `unpair` al teléfono (que borra su token y cancela sus reintentos de `hello`) y el escritorio no vuelve a emparejar solo hasta que pulses "Pair again" o se reconecte el cable. El estado "teléfono antiguo (heredado)" ya es alcanzable: una petición sin `X-FUP-Contract` ni token tras la orden `pair` lo marca. [macOS] [lectura de código para el estado heredado]

### Lanzadores nativos

- **macOS:** entradas "Crear lanzadores nativos" y "Quitar lanzadores nativos" en la bandeja. Crean un `.app` por aplicación del teléfono en `~/Applications/FUP`, con su icono. Quitar solo borra los que creó FUP para ese dispositivo. Si dos aplicaciones o dispositivos darían el mismo nombre, se desambigua con el paquete y luego con el id del dispositivo, y nunca se reemplaza el lanzador de otro dispositivo (en Windows igual; en Linux el nombre de archivo ya lleva el id del dispositivo y el nombre visible no cambia). [macOS] [lectura de código para Windows y Linux]
- **Segundo arranque de FUP:** abrir FUP otra vez no crea otra instancia: envía el mensaje `show` a la que ya corre (o la URL `fup://` si se pasó como argumento) y sale con código 0. Solo se aceptan `show` o URL `fup://`. [lectura de código]
- **Enlaces `fup://launch?device=<serie>&pkg=<paquete>`:** `FUP.app` registra el esquema `fup` (`app/info_mac.plist`). Si FUP acaba de arrancar, espera hasta 20 segundos a la lista de aplicaciones. [macOS]
- **Windows y Linux:** existen las implementaciones (`native_launcher_writer_win.cpp`, `native_launcher_writer_linux.cpp`) y se compilan según la plataforma en `FUP.pro`, pero no se han compilado ni ejecutado. [Win/Linux] [sin probar]

### Idiomas y empaquetado

- **Traducciones al inglés y al español** con archivos `.ts` de Qt (`fup_en_US.ts`, `fup_es.ts`, 121 mensajes cada uno), incorporadas al ejecutable (`embed_translations`). [macOS]
- **Script de empaquetado para macOS** `tools/package_macos.sh`: compila en un directorio aparte, ejecuta `macdeployqt`, firma ad hoc y comprueba el paquete (marcos de Qt, enlaces a Homebrew, `codesign --verify`, esquema `fup`). Con `FUP_MAKE_DMG=1` crea también un `.dmg`. Quita los módulos de Qt que la aplicación no usa (QtQml, QtQmlModels, QtQuick, QtVirtualKeyboard y los complementos `platforminputcontexts`, `virtualkeyboard` y `bearer`) y comprueba el cierre de dependencias con `otool`: el paquete queda en unos 34 MB y el `.dmg` en unos 18 MB. El paquete reducido **no se ha ejecutado** (solo comprobación estática). La firma ad hoc **no** es notarización. [macOS]
- **Firma del APK de release** configurable con `FUP_KEYSTORE`, `FUP_KEYSTORE_PASSWORD`, `FUP_KEY_ALIAS` y `FUP_KEY_PASSWORD`; sin ellas se genera `app-release-unsigned.apk`. [sin probar]

## Cambiado

- **scrcpy oficial 5.1.** Cada aplicación se abre con `--new-display=<tamaño>/<dpi> --start-app=+<paquete> -x`: una pantalla virtual por ventana. Solo se ve la aplicación (se añade `--no-vd-system-decorations`, sin barra de estado ni de navegación) y la ventana se cierra sola cuando la aplicación termina. Se usan el `adb` y el `scrcpy` del sistema (`PATH`, `/opt/homebrew/bin`, `/usr/local/bin`, `/usr/bin`); ya no hay rutas fijas a un fork. Las rutas guardadas que apuntan a archivos inexistentes o al fork antiguo se reemplazan por las del sistema. [emulador]
- **Iconos por HTTP en lugar de `run-as`.** El teléfono envía los iconos con `POST /launcher-icon` por el mismo canal que las notificaciones; la aplicación ya no necesita ser una compilación depurable. El escritorio responde `204` si ya tiene el mismo icono. [emulador]
- **Orden garantizado.** Primero la lista de aplicaciones, después los iconos y, para cada notificación, el icono antes que el aviso, todo desde un único hilo de trabajo. [emulador]
- Cada ventana de scrcpy se ejecuta bajo un nombre propio (enlace simbólico por aplicación) y es un proceso distinto con el nombre de la aplicación.
- Si scrcpy falla en los primeros 15 segundos se muestra su última salida.
- **Ventanas:** la ventana principal se titula "FUP" y el diálogo de configuración "Settings" ("Ajustes" en español); antes mostraban los títulos de plantilla.
- **Ventanas emergentes:** altura de tarjeta y separación fijas (8 px), el botón Enviar queda desactivado con una respuesta vacía o solo espacios, una notificación repetida siempre actualiza hora y acciones, y las ventanas emergentes y de llamada de un dispositivo que se quita desaparecen. [lectura de código]
- **Cierre de ventanas:** la ventana de una aplicación ya no depende de un evento leído del logcat (el escritorio no confía en el logcat para nada); se cierra con el vigilante de salida (`virtual_display_watcher`). [lectura de código]
- Variable de entorno `FUP_CACHE_DIR` (ruta absoluta sin `..`) para aislar la caché en pruebas; en macOS `QStandardPaths::CacheLocation` ignora `HOME`.
- Documentación actualizada: contrato de API, guía de compilación (Qt 5.15 con Homebrew `qt@5`), arquitectura, manual de usuario y notas de agentes.

## Seguridad

- **Autenticación por token** del teléfono hacia el escritorio (ver "Contrato v2"), con comparación en tiempo constante y límite de intentos fallidos.
- **Receptor de broadcast protegido con `android.permission.DUMP`:** solo el shell de adb puede enviar órdenes a la aplicación del teléfono.
- Copias de seguridad desactivadas (`allowBackup=false`) y reglas de exclusión totales, de modo que el token no se copia nunca.
- Tráfico en claro permitido únicamente hacia `localhost` y `127.0.0.1`.
- Servidor HTTP del escritorio endurecido: solo `127.0.0.1`, comprueba `Host`, limita cabeceras (64 KiB) y cuerpo (16 MiB), 10 s por petición, rechaza `Transfer-Encoding` y `Expect`, y valida los identificadores de dispositivo y paquete antes de usarlos en rutas de archivo.
- Servidor WebSocket: rechaza `Origin`, exige autenticación, limita mensajes y conexiones.
- Las órdenes al teléfono escapan los valores para el shell; la aplicación comprueba que el paquete y la actividad existen, están habilitados y exportados antes de arrancarlos.
- El texto de las notificaciones se muestra como texto plano (nunca HTML ni enlaces) y con longitud limitada.
- El archivo de configuración del escritorio se crea con permisos solo para el propietario (donde el sistema de archivos lo permite).
- La clave de firma (`/key`, `*.jks`, `*.keystore`, `*.p12`, `*.pfx`) está excluida del control de versiones. **Aviso:** el archivo `key` que ya estaba versionado debe tratarse como comprometido (ver `docs/release_1_1_0.md`).

## Corregido

- **Estabilidad del escritorio.** `adb devices` colgado se mata tras 10 segundos; las llamadas asíncronas a adb tienen límite de tiempo; los procesos que no arrancan se informan y se liberan. Los dispositivos `unauthorized` se registran una vez con la indicación de aceptar la solicitud en el teléfono.
- Si el puerto 44333 está ocupado, FUP muestra un aviso claro.
- Procesos y ventanas de scrcpy: se evita cerrar o reutilizar un proceso equivocado cuando una aplicación se reabre rápido.
- Al abrir FUP desde Finder o el Dock se encuentran `adb` y `scrcpy` aunque el `PATH` sea mínimo.
- La configuración de tamaños de ventana solo se escribe cuando cambia.
- **Caída corregida** en las animaciones de las tarjetas emergentes (punteros protegidos con `QPointer`). [lectura de código]
- Estabilidad del teléfono: ciclo de vida del servicio, carga útil JSON y manifiesto (cambios anteriores a esta rama ya integrados en `dev`).
- Al conceder los permisos de llamadas hace falta una orden `connect` después; FUP ya la envía. [emulador]

## Limitaciones conocidas

- **Audio de llamada en un solo sentido.** No se puede hablar desde el ordenador: Android no permite inyectar audio en una llamada celular y scrcpy no tiene canal de audio hacia el teléfono. La escucha en el ordenador es experimental y puede dar silencio según el teléfono y la versión de Android.
- **Sin botones si no hay ventana emergente.** Cuando el aviso sale como mensaje de la bandeja (canal WebSocket caído, teléfono heredado o sistema que no admite las tarjetas), `QSystemTrayIcon` no puede mostrar botones ni campo de respuesta.
- **macOS Focus / No molestar no se puede leer** desde Qt; por eso existe "Pausar avisos". Las tarjetas pueden aparecer con Focus activo.
- Solo se usa un teléfono por sesión de llamada (no se ha probado la llamada en espera).
- Re-emparejar con rotación del token no existe todavía: "Pair again" reenvía el token actual.

## Qué se comprobó y qué no

**Comprobado en el emulador (Android 17), según el resumen de QA:** emparejamiento, `hello`, WebSocket, lanzadores e iconos, claves de notificación, reglas de seguridad, `dismiss`, llamadas (contestar, colgar, rechazar) y resistencia (reconexión). scrcpy con `--new-display --start-app` y sin decoraciones comprobado en el emulador. Compilación de escritorio en macOS con Qt 5.15.

**No comprobado:**

- **Teléfono real**, en concreto uno con MIUI / HyperOS: la instalación sigue bloqueada por `INSTALL_FAILED_USER_RESTRICTED` hasta activar "Instalar vía USB" y "Depuración USB (ajustes de seguridad)". Todo lo que dependa del teléfono (permisos restringidos con `pm grant`, audio de llamada, ejecución de acciones que abren una actividad, ahorro de batería) está sin verificar.
- **Windows y Linux:** ni compilación ni ejecución, incluidos los lanzadores nativos de esas plataformas.
- Notarización y firma con Developer ID en macOS; firma del APK de release con un almacén nuevo.
- La escucha de audio de llamadas (`--audio-source=voice-call-downlink`).
- Que `File > Clear cache` borre realmente la caché (no se comprobó).

- Detección periódica de dispositivos: FUP consulta `adb devices` cada 5 s (hasta 15 s si no hay cambios) y vuelve a añadir un dispositivo que desapareció (por ejemplo tras `adb reconnect`), y restablece las reglas de `adb reverse` si se pierden [emulador]. Sin verificar con un teléfono real ni con varios dispositivos.
- Empaquetado macOS: el bundle incluye ahora `libsharpyuv` y el script falla si alguna referencia `@rpath` no se resuelve [macOS].
