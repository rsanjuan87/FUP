# Borrador de changelog: FUP 1.1.0

Cambios visibles para el usuario desde el commit `50dfd0c` (rama `fix/remove-run-as`, todavía sin hacer commit). Redactado a partir del código del árbol de trabajo (`app/`, `server/`, `tools/`) y de los documentos de diseño; el resultado de QA indicado al final es el del resumen de pruebas en emulador. Esta revisión del texto añade lo que llegó después del primer borrador (centro de control, Inicio, asistente de herramientas, notificaciones nativas de macOS, fondo de pantalla, FUP Desktop) y corrige los datos que el código ya no cumplía.

Leyenda de estado: **[emulador]** probado en el emulador Android 17; **[macOS]** compila y se ejecuta en macOS con Qt 5.15; **[sin probar]** implementado pero sin ejecutar; **[lectura de código]** descrito a partir del código, sin ejecutarlo; **[teléfono real]** pendiente de un teléfono físico; **[Win/Linux]** pendiente de Windows o Linux.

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
- **`POST /wallpaper`** (aditivo, sin cambiar el número de contrato): el teléfono envía su fondo de pantalla en Base64 (JPEG reducido a 800 px, tope de 1 MB en el cuerpo); el escritorio responde `200` si lo guarda y `204` si es idéntico al que ya tiene. [lectura de código]
- **`launch_on_display`** (orden del WebSocket, del teléfono al escritorio): FUP Desktop pide al escritorio arrancar una aplicación en su pantalla virtual; respuestas de error `no_desktop`, `bad_display` y `bad_request`. [lectura de código]
- **La identidad del teléfono (nombre, marca, modelo) no tiene endpoint:** el escritorio la lee por adb en cada conexión. El contrato lo documenta como "Device identity". [lectura de código]

### Centro de control

- **La ventana principal es ahora el centro de control**: una barra lateral con una tarjeta por dispositivo conocido (conectado o no, con su conexión USB / Wi-Fi (TCP), estado de emparejamiento y última conexión) y, a la derecha, el dispositivo seleccionado con su cuadrícula de aplicaciones, búsqueda y franja de emparejamiento. Atajos: Ctrl+Mayús+D (centro de control), Ctrl+Mayús+H (Inicio), F5 (recargar lista). [lectura de código]
- **Identidad del dispositivo:** el nombre se toma del que escribes tú, del que declara el teléfono, del modelo o del número de serie, por ese orden; se puede cambiar y restablecer en los ajustes del dispositivo. El icono se compone solo con el fondo de pantalla del teléfono y el logotipo de la marca. [lectura de código]
- **Ajustes por dispositivo** (diálogo "Ajustes del dispositivo", cuatro pestañas): Aplicaciones (Inicio), Notificaciones y llamadas (mostrar u ocultar por dispositivo), Pantalla y audio (tamaño y DPI por modo y por aplicación, vídeo, códec, redimensionado con la ventana, sonido) y Dispositivo (nombre, reconexión automática, restablecer y olvidar). Un ajuste sin valor propio usa el global. El código ya los lee al abrir una ventana de scrcpy, al decidir si muestra avisos o llamadas y al reconectar; falta confirmarlo en pruebas manuales. [lectura de código]
- **Olvidar dispositivo:** borra su nombre, icono, emparejamiento, caché de iconos y lanzadores, sin desinstalar la aplicación del teléfono. [lectura de código]
- **Ciclo de vida en macOS:** cerrar el centro de control lo deja en la bandeja y quita el icono del Dock; minimizar lo conserva. Abrir una aplicación desde un enlace o un lanzador no muestra el centro de control. [lectura de código]
- **Estado de las herramientas y del teléfono** en el propio panel (faltan herramientas, hay que actualizarlas, conecta el teléfono, autoriza el equipo, sin conexión, cargando, sin aplicaciones, sin resultados), cada uno con su acción. [lectura de código]
- **Recargar lista** (F5), **Archivo > Borrar caché** (borra los iconos del dispositivo seleccionado y pide la lista de nuevo) y ventana principal titulada "FUP". [lectura de código para Borrar caché]

### Inicio (Launchpad) por dispositivo

- **Cada teléfono tiene un Inicio**: panel flotante sin botón de cerrar (se cierra al hacer clic fuera, con Esc y al abrir una aplicación) con búsqueda, aplicaciones fijadas y recientes. Se abre desde la bandeja, la barra de herramientas, un clic en el icono de la bandeja y desde enlaces `fup://home?device=<serie>`. [lectura de código; sin probar a mano]
- **Cuatro estilos:** cuadrícula grande (por defecto en macOS), menú compacto (Windows), lista (Linux) y búsqueda primero. Ajustes por dispositivo: tamaño de iconos (32 a 128), orden A-Z o recientes, mostrar nombres, cerrar al abrir, borrar fijadas y recientes. [lectura de código]
- **Menú contextual** de cada aplicación: Abrir, Fijar o Quitar de Inicio, Agregar lanzador y Copiar enlace. Con el teléfono sin conexión muestra la última lista guardada. [lectura de código]

### Asistente de configuración y herramientas descargables

- **FUP ya no exige instalar `adb` ni `scrcpy`.** El asistente "Configurar FUP" (Bienvenida, Herramientas, Teléfono, Todo listo) descarga `adb` (platform-tools 37.0.4, de Google) y `scrcpy` 5.1 con su servidor (release `fup-tools-5.1.1` del repositorio `rsanjuan87/scrcpy`). Solo HTTPS y comprobación SHA-256 antes de descomprimir; ruta de búsqueda: copia gestionada, ruta personalizada, sistema. Las páginas indican estado, versión y acciones (Descargar, Actualizar, Reintentar, Cancelar, Usar la del sistema). [lectura de código]
- **Solo hay cliente `scrcpy` descargable para macOS con Apple Silicon** en el manifiesto incluido; en las demás plataformas hay que instalar scrcpy y dar su ruta en Ajustes. [lectura de código]
- **Actualizaciones:** comprobación en segundo plano (como mucho una vez cada 24 horas, desactivable) y aviso en la bandeja cuando hay herramientas nuevas. [lectura de código]
- **Entradas nuevas:** "Verificar herramientas..." (bandeja, Ayuda y Ajustes) y "Configurar teléfono..." (Ayuda y botón "Agregar dispositivo"). La página del teléfono repite los pasos de la depuración USB y lista los teléfonos conectados.
- **Instalación automática de la aplicación del teléfono** cuando el APK `fup.apk` está junto a la aplicación (`FUP.app/Contents/Resources/` o `FUP_APK`); `tools/package_macos.sh` lo copia. [lectura de código]
- **Permisos concedidos desde el escritorio al conectar:** `POST_NOTIFICATIONS`, `READ_PHONE_STATE`, `READ_CALL_LOG`, `READ_CONTACTS`, `ANSWER_PHONE_CALLS`, `READ_EXTERNAL_STORAGE`, `READ_MEDIA_IMAGES`, acceso a notificaciones y exclusión del ahorro de batería, en una sola orden de adb; lo que la ROM rechace se ignora. [lectura de código; sin verificar en teléfono real]

### Notificaciones

- **Ventanas emergentes propias** (`notification_popup`): tarjetas apilables en una esquina de la pantalla, con icono, nombre de la aplicación y texto. Se cierran solas, se pausan al pasar el ratón y se actualizan en el sitio cuando llega la misma notificación. Funcionan con tema claro y oscuro (colores de la paleta del sistema). [macOS]
- **Acciones en las notificaciones** desde el escritorio: botones de acción y **respuesta en línea** con campo de texto. [emulador] Cerrar la tarjeta envía `dismiss` y quita la notificación del teléfono. [emulador]
- **Notificaciones nativas de macOS** (estilo "Notificación del sistema", `UNUserNotificationCenter`): permiso la primera vez, botones de acción, respuesta en línea, agrupación por aplicación y teléfono, descartar en macOS descarta en el teléfono y clic en la notificación abre el dispositivo en el centro de control. Si no se pueden entregar, se muestra el aviso con botones y, si tampoco, la bandeja. Nuevo botón "Abrir los ajustes de notificaciones de macOS..." en Ajustes. [lectura de código; la entrega con una compilación firmada ad hoc está sin comprobar]
- **Pausar avisos** ("Pause notification popups"): acción marcable en el menú de la bandeja para no mostrar tarjetas. [sin probar]
- **Notificaciones desactivadas por dispositivo** (casilla en los ajustes del dispositivo): se reciben pero no se muestran. [lectura de código]
- Si no hay canal WebSocket o el teléfono es heredado, el aviso sale como mensaje de la bandeja, como antes (sin botones).

### Llamadas

- **Aviso de llamada entrante** con número y nombre del contacto, y botones **Contestar**, **Rechazar** y **Colgar** desde el escritorio. [emulador con `adb emu gsm`]
- **Permisos de llamadas:** al conectarse un teléfono con soporte de llamadas, FUP intenta conceder por adb los permisos y, si faltan, muestra un diálogo que los explica (`READ_PHONE_STATE`, `READ_CALL_LOG`, `READ_CONTACTS`, `ANSWER_PHONE_CALLS`) y los concede por USB con `pm grant`. Después de conceder, FUP envía la orden `connect` para que la aplicación los aplique. [emulador]
- **Audio de la llamada en el ordenador, activado por defecto** (ajuste "Escuchar (experimental)"): al pasar la llamada a "en curso" FUP reproduce el audio con scrcpy y `--audio-source=voice-call` (audio de la llamada y micrófono de la llamada del teléfono, sin vídeo ni ventana). El botón del panel lo detiene o lo reanuda y la primera vez que se pulsa en cada ejecución pide confirmación. **Solo un sentido**: tu micrófono no llega a la llamada. El primer borrador decía que estaba desactivado y que usaba `voice-call-downlink`. [sin probar] [teléfono real]
- **Llamadas desactivadas por dispositivo** (casilla en los ajustes del dispositivo): no hay panel ni audio. [lectura de código]

### Estado del emparejamiento

- **Indicador de estado del dispositivo** en el centro de control ("Connected", "Paired, reconnecting...", "Pairing...", "Not paired") con acciones **Pair this phone**, **Pair again** (vuelve a enviar el token actual) y **Unpair**, además de la línea de la tarjeta y la fila de la bandeja. "Unpair" envía primero la orden `unpair` al teléfono (que borra su token y cancela sus reintentos de `hello`) y el escritorio no vuelve a emparejar solo hasta que pulses "Pair again" o se reconecte el cable. El estado "teléfono antiguo (heredado)" ya es alcanzable: una petición sin `X-FUP-Contract` ni token tras la orden `pair` lo marca. [macOS] [lectura de código para el estado heredado]

### Fondo de pantalla y logotipo de marca

- **Fondo de pantalla del teléfono** en el icono del dispositivo: la aplicación lo envía al conectar (JPEG reducido, con los permisos `READ_EXTERNAL_STORAGE` / `READ_MEDIA_IMAGES`) y el escritorio lo guarda en la caché del dispositivo. [lectura de código]
- **Logotipo de la marca** (Samsung, Xiaomi, Motorola, Google, OnePlus, OPPO, realme, vivo, HONOR, Huawei, Nothing, Sony, Nokia, ASUS, Lenovo, ZTE, TCL, LG): se deduce del fabricante y del modelo y se descarga una vez de `logoapi.sh` (SVG, guardado en la carpeta de datos, `brands`). **Es la primera conexión a internet que hace el escritorio por su cuenta además de las herramientas**, y el manual de usuario lo indica en Privacidad. [lectura de código]

### FUP Desktop

- La acción "Pantalla virtual del tamaño del escritorio" (Cast) abre una pantalla virtual del tamaño de la pantalla del ordenador y arranca en ella **FUP Desktop**, una interfaz de escritorio de la aplicación del teléfono con barra de estado, barra de tareas y panel de inicio. Las aplicaciones se lanzan en esa pantalla con `launch_on_display`. [lectura de código; sin probar de punta a punta]

### Lanzadores nativos

- **macOS:** los lanzadores se crean en `~/Applications/Apps de FUP/<dispositivo>/` (una carpeta por dispositivo, con el nombre que le diste; antes, todo junto en `~/Applications/FUP`) y las acciones se llaman **Agregar lanzador**, **Agregar todos los lanzadores**, **Quitar lanzador** y **Quitar todos los lanzadores** (bandeja, menú contextual y cuadrícula; antes "Crear lanzadores nativos" y "Quitar lanzadores nativos"). Quitar solo borra los que creó FUP para ese dispositivo. Si dos aplicaciones o dispositivos darían el mismo nombre, se desambigua con el paquete y luego con el id del dispositivo, y nunca se reemplaza el lanzador de otro dispositivo (en Windows igual; en Linux el nombre de archivo ya lleva el id del dispositivo y el nombre visible no cambia). Al crear lanzadores de un dispositivo, FUP mueve a su carpeta nueva los que reconoce como suyos en `~/Applications/FUP`. Si cambias el nombre del dispositivo, se renombran su carpeta y su lanzador de Inicio. [macOS] [lectura de código para la migración y los nombres]
- **Lanzador de Inicio por dispositivo** (`fup://home?device=<serie>`): el código lo crea y lo actualiza, pero el único sitio que lo crea o lo quita (`DeviceCenter`) no se abre desde la interfaz actual. [lectura de código]
- **Segundo arranque de FUP:** abrir FUP otra vez no crea otra instancia: envía el mensaje `show` a la que ya corre (o la URL `fup://` si se pasó como argumento) y sale con código 0. Solo se aceptan `show` o URL `fup://`. [lectura de código]
- **Enlaces `fup://launch?device=<serie>&pkg=<paquete>`:** `FUP.app` registra el esquema `fup` (`app/info_mac.plist`). Si FUP acaba de arrancar, espera hasta 20 segundos a la lista de aplicaciones. Se abren sin pedir confirmación y con limitación de frecuencia (un enlace de aplicación cada 2 s, uno de Inicio cada 1 s). [lectura de código]
- **Windows y Linux:** existen las implementaciones (`native_launcher_writer_win.cpp`, `native_launcher_writer_linux.cpp`) y se compilan según la plataforma en `FUP.pro`, pero no se han compilado ni ejecutado. [Win/Linux] [sin probar]

### Idiomas y empaquetado

- **Traducciones al inglés y al español** con archivos `.ts` de Qt (`fup_en_US.ts`, `fup_es.ts`, 508 mensajes cada uno y ninguno pendiente en el árbol de trabajo), incorporadas al ejecutable (`embed_translations`). Falta comprobar con la aplicación en español que no quede texto en inglés. [lectura de código]
- **Script de empaquetado para macOS** `tools/package_macos.sh`: compila en un directorio aparte, ejecuta `macdeployqt`, firma ad hoc y comprueba el paquete (marcos de Qt, enlaces a Homebrew, `codesign --verify`, esquema `fup`). Con `FUP_MAKE_DMG=1` crea también un `.dmg`. Quita los módulos de Qt que la aplicación no usa (QtQml, QtQmlModels, QtQuick, QtVirtualKeyboard y los complementos `platforminputcontexts`, `virtualkeyboard` y `bearer`) y comprueba el cierre de dependencias con `otool`: el paquete queda en unos 34 MB y el `.dmg` en unos 18 MB. El bundle incluye ahora `libsharpyuv` y el script falla si alguna referencia `@rpath` no se resuelve. El script también comprueba que `app/tools_manifest.json` es válido para la arquitectura del Mac, que `app/imgs.qrc` lo incluye y que el paquete no lleva `adb`, `scrcpy` ni `scrcpy-server`. El paquete reducido **no se ha ejecutado** (solo comprobación estática). La firma ad hoc **no** es notarización. [macOS]
- **Firma del APK de release** configurable con `FUP_KEYSTORE`, `FUP_KEYSTORE_PASSWORD`, `FUP_KEY_ALIAS` y `FUP_KEY_PASSWORD`; sin ellas se genera `app-release-unsigned.apk`. [sin probar]

## Cambiado

- **scrcpy 5.1.** Cada aplicación se abre con `--new-display=<tamaño>/<dpi> --start-app=+<paquete> -x`: una pantalla virtual por ventana. Solo se ve la aplicación (se añade `--no-vd-system-decorations`, sin barra de estado ni de navegación) y la ventana se cierra sola cuando la aplicación termina. Las herramientas las gestiona FUP (ver "Asistente de configuración") o se toman del sistema (`PATH`, `/opt/homebrew/bin`, `/usr/local/bin`, `/usr/bin`); ya no hay rutas fijas a un fork. Las rutas guardadas que apuntan a archivos inexistentes o al fork antiguo se reemplazan por las del sistema. [emulador]
- **Vídeo en las ventanas** configurable (escalar a la ventana, centrado a tamaño real o forzar una resolución grande, esta última experimental con aviso) y códec h264, h265 o av1, global y por dispositivo. [lectura de código]
- **Iconos por HTTP en lugar de `run-as`.** El teléfono envía los iconos con `POST /launcher-icon` por el mismo canal que las notificaciones; la aplicación ya no necesita ser una compilación depurable. El escritorio responde `204` si ya tiene el mismo icono. [emulador]
- **Orden garantizado.** Primero la lista de aplicaciones, después los iconos y, para cada notificación, el icono antes que el aviso, todo desde un único hilo de trabajo. [emulador]
- Cada ventana de scrcpy se ejecuta bajo un nombre propio (enlace simbólico por aplicación) y es un proceso distinto con el nombre de la aplicación; en macOS cada ventana tiene además su icono y nombre en el Dock. [lectura de código para el Dock]
- Si scrcpy falla en los primeros 15 segundos se muestra su última salida.
- **Ventanas:** la ventana principal se titula "FUP" y el diálogo de configuración "Settings" ("Ajustes" en español); antes mostraban los títulos de plantilla.
- **Ventanas emergentes:** altura de tarjeta y separación fijas (8 px), el botón Enviar queda desactivado con una respuesta vacía o solo espacios, una notificación repetida siempre actualiza hora y acciones, y las ventanas emergentes y de llamada de un dispositivo que se quita desaparecen. [lectura de código]
- **Cierre de ventanas:** la ventana de una aplicación ya no depende de un evento leído del logcat (el escritorio no confía en el logcat para nada); se cierra con el vigilante de salida (`virtual_display_watcher`). [lectura de código]
- **Detección periódica de dispositivos:** FUP consulta `adb devices` cada 5 s (hasta 15 s si no hay cambios) y vuelve a añadir un dispositivo que desapareció (por ejemplo tras `adb reconnect`), y restablece las reglas de `adb reverse` si se pierden (cada 30 s como mucho; se puede desactivar por dispositivo con "Reconectar automáticamente si se pierde la conexión") [emulador]. Sin verificar con un teléfono real ni con varios dispositivos.
- **Aplicación Android:** nuevo icono y tema verde, pantalla principal con el estado de la conexión y guía de permisos (en rediseño al cerrar este borrador). [lectura de código]
- Variable de entorno `FUP_CACHE_DIR` (ruta absoluta sin `..`) para aislar la caché en pruebas; en macOS `QStandardPaths::CacheLocation` ignora `HOME`. `FUP_DATA_DIR` hace lo mismo con la carpeta de datos (herramientas, logotipos).
- Documentación actualizada: contrato de API (con `POST /wallpaper`, `launch_on_display` y la identidad del dispositivo), guía de compilación (Qt 5.15 con Homebrew `qt@5`), arquitectura, manual de usuario y notas de agentes.

## Seguridad

- **Autenticación por token** del teléfono hacia el escritorio (ver "Contrato v2"), con comparación en tiempo constante y límite de intentos fallidos.
- **Receptor de broadcast protegido con `android.permission.DUMP`:** solo el shell de adb puede enviar órdenes a la aplicación del teléfono.
- Copias de seguridad desactivadas (`allowBackup=false`) y reglas de exclusión totales, de modo que el token no se copia nunca.
- Tráfico en claro permitido únicamente hacia `localhost` y `127.0.0.1`.
- Servidor HTTP del escritorio endurecido: solo `127.0.0.1`, comprueba `Host`, limita cabeceras (64 KiB) y cuerpo por ruta (1 MB para iconos y fondo de pantalla, 512 KB para notificaciones y lanzadores, 16 KB para el resto), 10 s por petición, 16 conexiones a la vez, rechaza `Transfer-Encoding`, `Expect` y cualquier petición con `Origin`, y valida los identificadores de dispositivo y paquete antes de usarlos en rutas de archivo. (El primer borrador decía 16 MiB; el código nunca admite más de 1 MB.)
- Servidor WebSocket: rechaza `Origin`, exige autenticación, limita mensajes y conexiones. La petición `launch_on_display` solo se acepta para la pantalla virtual de FUP Desktop del propio dispositivo y con paquete y actividad validados.
- Las descargas de herramientas usan solo HTTPS, comprueban SHA-256 contra el manifiesto, rechazan archivos con rutas que se salen de la carpeta de destino y descartan lo que no coincide. [lectura de código]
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

- **Audio de llamada en un solo sentido.** No se puede hablar desde el ordenador: Android no permite inyectar audio en una llamada celular y scrcpy no tiene canal de audio hacia el teléfono (el micrófono del Mac hacia el teléfono es una decisión abierta). La escucha en el ordenador es experimental y puede dar silencio según el teléfono y la versión de Android.
- **Sin botones si no hay ventana emergente ni notificación nativa.** Cuando el aviso sale como mensaje de la bandeja (canal WebSocket caído, teléfono heredado, sistema que no admite las tarjetas o un sistema distinto de macOS con el estilo "Notificación del sistema"), `QSystemTrayIcon` no puede mostrar botones ni campo de respuesta.
- **macOS Focus / No molestar no se puede leer** desde Qt; por eso existe "Pausar avisos". Las tarjetas pueden aparecer con Focus activo.
- Solo se usa un teléfono por sesión de llamada (no se ha probado la llamada en espera).
- Re-emparejar con rotación del token no existe todavía: "Pair again" reenvía el token actual.
- **El icono del dispositivo no se puede cambiar a mano** ni se puede crear o quitar el lanzador de Inicio desde la interfaz: ambas funciones viven en `DeviceCenter`, que ningún código abre. [lectura de código]
- **Solo hay descarga automática de `scrcpy` para macOS con Apple Silicon** (el manifiesto incluido).
- **El logotipo de la marca necesita internet** la primera vez (sin red se usa un icono genérico).

## Qué se comprobó y qué no

**Comprobado en el emulador (Android 17), según el resumen de QA:** emparejamiento, `hello`, WebSocket, lanzadores e iconos, claves de notificación, reglas de seguridad, `dismiss`, llamadas (contestar, colgar, rechazar) y resistencia (reconexión). scrcpy con `--new-display --start-app` y sin decoraciones comprobado en el emulador. Compilación de escritorio en macOS con Qt 5.15.

**No comprobado:**

- **Teléfono real**, en concreto uno con MIUI / HyperOS: la instalación sigue bloqueada por `INSTALL_FAILED_USER_RESTRICTED` hasta activar "Instalar vía USB" y "Depuración USB (ajustes de seguridad)". Todo lo que dependa del teléfono (permisos restringidos con `pm grant`, audio de llamada, ejecución de acciones que abren una actividad, ahorro de batería, fondo de pantalla) está sin verificar.
- **Interfaz nueva de escritorio** (centro de control, Inicio, asistente, ajustes por dispositivo, notificaciones nativas de macOS, FUP Desktop, `POST /wallpaper`, `launch_on_display`): descrita a partir del código; la prueba manual (Inicio como ventana emergente, ciclo de vida del Dock, notificaciones nativas, fondo y logotipo, audio de llamada con `adb emu gsm call`) está pendiente.
- **Windows y Linux:** ni compilación ni ejecución, incluidos los lanzadores nativos de esas plataformas.
- Notarización y firma con Developer ID en macOS; firma del APK de release con un almacén nuevo.
- La escucha de audio de llamadas (`--audio-source=voice-call`) en un teléfono.
- Las traducciones con la aplicación ejecutada en español (sin texto en inglés visible).
- La publicación del release del fork con las herramientas (pendiente de la decisión del propietario sobre la revisión de licencias LGPL).
