# Manual de usuario de FUP

Versión 1.1.0.

FUP (FakeYourPhone) refleja tu teléfono Android en el escritorio: muestra sus notificaciones (con botones y respuesta rápida), avisa de las llamadas y abre sus aplicaciones en ventanas propias del escritorio.

Se compone de dos partes:

- La aplicación de escritorio (bandeja del sistema), hecha con Qt. Su ventana principal es el **centro de control**.
- La aplicación complementaria para Android (APK), que envía las notificaciones, los eventos de llamada, la lista de aplicaciones y el fondo de pantalla.

Los nombres de la interfaz que aparecen en este manual son los de la traducción al español (`app/fup_es.ts`); cuando ayuda a encontrarlos, el original en inglés va entre paréntesis. La interfaz sigue el idioma del sistema (inglés o español).

**Qué está comprobado.** Este manual se redactó a partir del código de la rama de trabajo. Lo que solo se leyó, sin ejecutarlo, está marcado como **sin verificar**. Todo lo que depende de un teléfono físico (sobre todo Xiaomi) tampoco se ha comprobado: el desarrollo se probó en un emulador Android y en macOS.

## Qué necesitas

- Un ordenador con macOS (es la plataforma probada). En Windows y Linux la aplicación compila, pero no se ha comprobado allí; los lanzadores nativos de esas dos plataformas existen en el código y **no están verificados** (ver Lanzadores nativos).
- Un teléfono Android 7.0 o superior (API 24). Contestar llamadas desde el escritorio necesita Android 8 o superior, y rechazar o colgar, Android 9 o superior.
- Un cable USB (o adb por red ya configurado).
- Las herramientas `adb` y `scrcpy`. **No tienes que instalarlas a mano**: FUP las descarga la primera vez (ver el apartado siguiente). Si ya las tienes instaladas, FUP puede usar las tuyas.

## Primer arranque: herramientas y asistente

La primera vez que abres FUP aparece el asistente **Configurar FUP** (*Set up FUP*), con cuatro páginas: Bienvenida, Herramientas, Teléfono y Todo listo. El asistente reaparece más adelante solo si falta una herramienta que FUP puede descargar o si las versiones de scrcpy no coinciden. Puedes abrirlo cuando quieras con **Verificar herramientas...** (menú de la bandeja, menú Ayuda o Ajustes) y con **Configurar teléfono...** (menú Ayuda, o el botón **Agregar dispositivo** del centro de control), que abre la página del teléfono.

### Herramientas descargadas

FUP necesita tres herramientas: `adb`, el cliente `scrcpy` y el servidor de scrcpy. En la página **Herramientas** cada una muestra su estado (*Lista*, *No encontrada*, *Versiones distintas*, *Falló*) y de dónde sale (*Instalada por FUP*, *Ruta personalizada* o *Encontrada en este equipo*):

- Botones **Descargar todo**, **Descargar** / **Actualizar** / **Reintentar** por herramienta y **Cancelar** durante una descarga.
- Si FUP encuentra una herramienta en tu sistema, puedes elegir **Usar la del sistema** o **Usar la copia de FUP**. El orden de búsqueda es: copia instalada por FUP, ruta personalizada de Ajustes y, por último, la del sistema (`PATH`, `/opt/homebrew/bin`, `/usr/local/bin`, `/usr/bin`).
- Qué se descarga, según el manifiesto incluido en esta versión: `adb` (platform-tools 37.0.4) de Google (`dl.google.com`) y `scrcpy` 5.1 con su servidor del repositorio `rsanjuan87/scrcpy` en GitHub (release `fup-tools-5.1.1`). Las descargas usan solo HTTPS y FUP comprueba la suma SHA-256 de cada archivo antes de descomprimirlo; si no coincide, lo descarta.
- **Plataformas:** el manifiesto incluido trae el cliente `scrcpy` únicamente para macOS con Apple Silicon (`macos-arm64`). En otras plataformas FUP muestra "No hay descarga para este equipo" y tienes que instalar scrcpy tú y poner su ruta en Ajustes (**Custom scrcpy path**).
- scrcpy exige que cliente y servidor sean de la misma versión; si no lo son, la herramienta aparece como *Versiones distintas* y hay que descargarlas de nuevo.
- Las herramientas se guardan en la carpeta de datos de FUP (en macOS, `~/Library/Application Support/FUP`; la subcarpeta `bin` guarda los binarios). Una vez descargadas, FUP funciona sin conexión a internet.

### Actualizaciones de las herramientas

Con **Buscar actualizaciones de las herramientas automáticamente** activado (por defecto, en Ajustes), FUP consulta en segundo plano, como mucho una vez cada 24 horas, si hay un conjunto de herramientas más nuevo. Si lo hay, la bandeja muestra el mensaje "Actualización de herramientas de FUP" y la página Herramientas ofrece **Actualizar herramientas**. También puedes pulsar **Buscar actualizaciones** a mano. La consulta no bloquea la aplicación.

## Preparar el teléfono

### Activar la depuración USB

1. Ajustes > Acerca del teléfono. Toca siete veces el número de compilación (o la versión de MIUI / HyperOS) hasta que aparezca el mensaje de que eres desarrollador.
2. Ajustes > Opciones de desarrollador (en algunos teléfonos está dentro de "Ajustes adicionales").
3. Activa **Depuración USB**.
4. Conecta el cable. En la pantalla del teléfono aparece la solicitud de autorización del ordenador. Marca "Permitir siempre desde este ordenador" y acepta.

La página **Teléfono** del asistente repite estos pasos y lista los teléfonos conectados con su estado (*listo*, *acepta el aviso de depuración USB en el teléfono*, *sin conexión*).

#### Xiaomi (MIUI / HyperOS)

En estos teléfonos hay dos opciones adicionales que hay que activar, o la instalación del APK falla con `INSTALL_FAILED_USER_RESTRICTED`:

- **Instalar vía USB**
- **Depuración USB (ajustes de seguridad)**

Las dos están en Opciones de desarrollador. Es posible que el sistema te pida iniciar sesión con una cuenta Xiaomi y que exija tener una tarjeta SIM o datos móviles activos para activarlas. Después de activarlas, conecta el teléfono otra vez.

**Sin verificar:** FUP todavía no se ha probado de punta a punta en un teléfono Xiaomi real, justo por esta restricción. Todo lo descrito en este manual se comprobó en un emulador o se leyó del código; el comportamiento en tu teléfono (sobre todo notificaciones con botones, permisos de llamadas y captura de audio) puede variar.

### La aplicación de Android

- **Instalación automática.** Al conectar un teléfono que no tiene la aplicación FUP, el escritorio la instala con `adb install -r` si encuentra el archivo `fup.apk` junto a la aplicación (en macOS, dentro de `FUP.app/Contents/Resources/`, o la ruta indicada en la variable de entorno `FUP_APK`). Lo intenta una vez por teléfono y por ejecución. El script `tools/package_macos.sh` copia ahí el APK de depuración si existe. Si no hay `fup.apk`, no instala nada y lo anota en el registro.
- **Instalación manual.** Con el teléfono conectado y la depuración USB aceptada:

  ```
  adb install -r app-debug.apk
  ```

  Si hay varios dispositivos conectados, indica el tuyo con `adb -s <número_de_serie> install -r app-debug.apk`. Los dispositivos conectados se listan con `adb devices`.

### Permisos del teléfono

Al conectar, el escritorio intenta conceder por adb, en una sola orden, todo lo que la aplicación del teléfono necesita (las órdenes que falten o que la ROM rechace se ignoran sin avisar):

| Permiso o ajuste | Para qué sirve |
|------------------|----------------|
| Acceso a notificaciones (listener de notificaciones) | Enviar las notificaciones al escritorio |
| `POST_NOTIFICATIONS` (Android 13 o superior) | Que la aplicación muestre sus propios avisos |
| `READ_PHONE_STATE` | Detectar llamadas entrantes, en curso y finalizadas |
| `READ_CALL_LOG` | Mostrar el número de quien llama |
| `READ_CONTACTS` | Mostrar el nombre del contacto |
| `ANSWER_PHONE_CALLS` | Contestar, rechazar y colgar desde el escritorio |
| `READ_EXTERNAL_STORAGE` y `READ_MEDIA_IMAGES` | Leer el fondo de pantalla para mostrarlo en la tarjeta del dispositivo |
| Exclusión del ahorro de batería | Que Android no pare la aplicación en segundo plano |

Si el teléfono rechaza alguno, la función correspondiente falta hasta que lo concedas a mano en el teléfono:

- **Acceso a notificaciones:** abre FUP en el teléfono y usa el botón que lleva a la configuración de acceso a notificaciones, o ve a mano a Ajustes > Notificaciones > Acceso a notificaciones (el nombre exacto cambia según el fabricante) y activa **FUP**. Android muestra una advertencia sobre lo que puede leer la aplicación; acéptala solo si quieres usar las notificaciones espejo. Si Android dice "Ajuste restringido", abre la información de la aplicación, el menú de tres puntos y elige "Permitir ajustes restringidos".
- **Permisos de llamadas:** ver Llamadas > Permisos de llamadas.
- **Batería:** si el teléfono ahorra batería de forma agresiva (muy habitual en Xiaomi), quita las restricciones de batería a FUP y permite el inicio automático.

La aplicación del teléfono muestra el estado de la conexión con el escritorio y guía para los permisos que falten. Su pantalla principal está en rediseño y este manual no detalla sus textos.

**Sin verificar:** que Android permita conceder por adb los permisos restringidos (registro de llamadas, contestar llamadas) y el acceso a notificaciones en un teléfono real a una aplicación instalada con `adb install`.

## Conectar el teléfono

1. Inicia FUP en el ordenador. Aparece un icono en la bandeja del sistema (barra de menús en macOS) y, salvo que FUP arranque en segundo plano o desde un enlace `fup://`, se abre el centro de control.
2. Conecta el teléfono por USB. FUP detecta el dispositivo, prepara el reenvío de puertos (`adb reverse`), concede los permisos, envía al teléfono su clave de emparejamiento, pide a la aplicación su lista de aplicaciones y comienza a recibir notificaciones.
3. En la barra lateral del centro de control aparece una tarjeta para el teléfono. La conexión puede ser **USB** o **Wi-Fi (TCP)**.

Si algo se queda a medias, usa **Reconectar** en la bandeja o en el panel del dispositivo, o **Recargar lista** (F5) en la barra de herramientas. Mientras esté marcada la casilla **Reconectar automáticamente si se pierde la conexión** (Ajustes del dispositivo > Dispositivo, activada por defecto), FUP restablece cada pocos segundos el reenvío de puertos si se pierde y despierta la aplicación del teléfono cuando una orden encuentra el canal en vivo caído.

## Emparejamiento

Para que solo tu teléfono pueda enviar notificaciones al escritorio, FUP genera una clave (token) por dispositivo y la entrega a la aplicación del teléfono por adb. No tienes que escribir nada: ocurre solo cada vez que conectas el teléfono, así que reinstalar la aplicación o borrar sus datos se arregla reconectando.

El estado aparece en tres sitios: la franja de estado bajo el encabezado del dispositivo en el centro de control (con un botón de acción a la derecha), la línea de la tarjeta del dispositivo y una fila al inicio del menú de la bandeja con el formato `<modelo> - <estado>`.

| Estado | Qué significa | Botón |
|--------|---------------|-------|
| Conectado (*Connected*) | Emparejado y con el canal en vivo activo. Notificaciones con botones y control de llamadas disponibles | Desemparejar (*Unpair*) |
| Emparejado, reconectando... (*Paired, reconnecting...*) | El teléfono está emparejado pero el canal en vivo está caído; FUP reintenta | Emparejar de nuevo (*Pair again*) |
| Emparejando... (*Pairing...*) | FUP envió la clave y espera la confirmación del teléfono. Mantenlo conectado y desbloqueado | Emparejar de nuevo (*Pair again*) |
| Sin emparejar (*Not paired*) | Las notificaciones de este teléfono no se muestran hasta emparejarlo | Emparejar este teléfono (*Pair this phone*) |
| Aplicación del teléfono antigua (limitada) | La aplicación del teléfono es de una versión anterior: sin botones ni llamadas. Actualiza el APK | ninguno |

- **Emparejar de nuevo** y **Emparejar este teléfono** vuelven a enviar la clave al teléfono.
- **Desemparejar** avisa primero al teléfono (que borra su clave y deja de reintentar), borra la clave en el escritorio y cierra el canal en vivo. FUP no vuelve a emparejar el teléfono por su cuenta: hasta que pulses **Emparejar de nuevo** o vuelvas a conectar el cable, queda sin emparejar.
- En el panel del dispositivo, la pestaña **Dispositivo** tiene además el botón **Emparejar** / **Desemparejar**.
- En el teléfono, la aplicación indica que no está emparejada mientras no lo esté; mientras tanto no envía notificaciones.

**Sin verificar:** el estado "Aplicación del teléfono antigua (limitada)" aparece cuando llega una petición sin contrato ni clave después de enviar la clave (deducido del código, no probado). Tampoco se probó en un teléfono real el efecto exacto de Desemparejar sobre un teléfono que ya tiene la clave.

## El centro de control

El centro de control es la ventana principal de FUP. Se abre al iniciar la aplicación, desde el menú de la bandeja (**Mostrar lanzador** o **Centro de control...**), con Ctrl+Mayús+D (⌘⇧D en macOS; en este manual, Ctrl es ⌘ en macOS), con un doble clic en el icono de la bandeja y, en macOS, al hacer clic en el icono del Dock o al abrir FUP por segunda vez.

### Barra lateral: dispositivos

La barra lateral lista todos los teléfonos que FUP conoce, conectados o no. Cada tarjeta muestra el icono, el nombre y una línea con la conexión y el emparejamiento (por ejemplo, `USB · Emparejado`), junto con una marca de estado ("Conectado y emparejado" o "Requiere atención"). Los conectados van primero, y el resto por la última vez que se vieron. Un teléfono desconectado sigue en la lista, con su última conexión; su Inicio muestra la última lista de aplicaciones guardada.

- **Agregar dispositivo** abre el asistente en la página del teléfono.
- **Ajustes** abre los ajustes globales (ver Ajustes globales).
- Sin dispositivos conocidos aparece "Aún no hay dispositivos" y el botón **Configurar teléfono...**.
- Haz clic en una tarjeta para ver ese dispositivo a la derecha.

### Panel del dispositivo

A la derecha ves el icono, el nombre, el identificador (el número de serie de adb) y el estado del dispositivo, la franja de emparejamiento, un cuadro **Buscar aplicaciones** (Ctrl+F) y la cuadrícula con las aplicaciones del teléfono. Un clic abre la aplicación en su propia ventana (ver Abrir aplicaciones como ventanas). Con el botón derecho en una aplicación:

- **Abrir** y **Abrir como pantalla del teléfono**.
- **Fijar en Inicio** / **Quitar de Inicio**.
- **Agregar lanzador** / **Quitar lanzador** (si la plataforma admite lanzadores nativos) y **Copiar enlace fup://**.

Con el botón derecho en el fondo de la cuadrícula: **Agregar todos los lanzadores**, **Quitar todos los lanzadores** y **Actualizar lista de aplicaciones** (Ctrl+R). El pie muestra el número de aplicaciones y, si hay un filtro, "N de M aplicaciones"; si el teléfono informa de la batería, también se muestra.

Cuando no hay nada que mostrar, el panel explica por qué y ofrece una acción: faltan herramientas (**Instalar herramientas...**), hay que actualizarlas, no hay teléfono (**Configurar teléfono...**, **Buscar de nuevo**), el teléfono no ha autorizado el ordenador, está sin conexión, está cargando la lista o no ha enviado ninguna (**Actualizar lista**).

### Nombre e icono del dispositivo

- **Nombre.** El que ves es, por orden de preferencia: el nombre que tú le pongas, el nombre que el propio teléfono declara (el que se ve en sus ajustes), el modelo y, al final, el identificador. Se cambia en **Ajustes del dispositivo** > pestaña **Dispositivo** (campo **Nombre**; **Restablecer nombre** vuelve al automático). Si el dispositivo ya tiene lanzadores nativos en macOS, su carpeta y el lanzador de Inicio se renombran con él.
- **Icono.** Es automático: FUP lo compone con el fondo de pantalla del teléfono (que la aplicación envía al conectar) y, encima, el logotipo de la marca. El logotipo se deduce del fabricante y del modelo (Samsung, Xiaomi, Motorola, Google, OnePlus y otros) y se descarga una vez de `logoapi.sh` (ver Privacidad). Sin fondo ni logotipo se usa un icono genérico de teléfono. Este icono se ve en las tarjetas, en la ventana de Inicio y en los lanzadores.

**Sin verificar:** el cambio manual del icono (teléfono, tableta, plegable o una imagen propia) existe en el código (`app/device_center.cpp`), pero la ventana donde está no se abre desde ningún sitio de la interfaz actual, así que no puedes cambiar el icono a mano.

### Barra de herramientas y menús

La barra tiene a la izquierda **Recargar lista** (F5) y **Ajustes**, y a la derecha las acciones del dispositivo seleccionado:

| Acción | Qué hace |
|--------|----------|
| Pantalla del dispositivo (*Device screen*) | Transmite la pantalla principal del teléfono en una ventana |
| Pantalla virtual del tamaño del escritorio (*Virtual screen desktop size*) | Abre una pantalla virtual del tamaño de tu pantalla con FUP Desktop (ver más abajo) |
| Audio | Transmite el audio del teléfono |
| Notificaciones | Activa o desactiva, en esta sesión, las notificaciones de este teléfono; si falta el acceso a notificaciones en el teléfono, ofrece abrir ese ajuste |
| Inicio | Abre el Inicio del dispositivo (Ctrl+Mayús+H) |
| Ajustes del dispositivo | Abre los ajustes del dispositivo |

Los menús repiten estas acciones: **Archivo** (Ajustes, Borrar caché, Salir), **Dispositivos** (Transmitir, Inicio, Centro de control, Ajustes del dispositivo) y **Ayuda** (Verificar herramientas..., Configurar teléfono..., Acerca de). Las acciones del dispositivo se desactivan, con la explicación "Conecta el dispositivo para usar esto", mientras está desconectado.

**Archivo > Borrar caché** borra los iconos guardados del dispositivo seleccionado (no toda la caché) y pide al teléfono que envíe de nuevo la lista y los iconos (leído del código, no probado a mano).

### FUP Desktop (pantalla virtual con escritorio)

La acción **Pantalla virtual del tamaño del escritorio** abre una pantalla virtual con el tamaño de tu pantalla y arranca en ella **FUP Desktop**, una interfaz de escritorio de la aplicación del teléfono con barra de estado, barra de tareas y panel de inicio con las aplicaciones. Las aplicaciones que abras desde ahí se lanzan en esa misma pantalla virtual. Si la aplicación del teléfono falta o está desactualizada, FUP cierra la ventana y muestra un mensaje.

**Sin verificar:** esta función se leyó del código (`Device::startDesktopShell`, `server/.../desktop/`) y no se probó de punta a punta.

### Dock y bandeja (macOS)

Cerrar el centro de control no cierra FUP: vuelve a la bandeja para seguir sincronizando y el icono desaparece del Dock. Minimizar sí mantiene el icono del Dock. El Dock solo muestra el icono de FUP mientras el centro de control está visible. Abrir una aplicación desde un enlace `fup://` o un lanzador nativo no muestra el centro de control, ni siquiera cuando FUP arranca por ese enlace. Cada ventana de una aplicación espejada tiene en el Dock su propio icono, con el nombre y el icono de esa aplicación.

**Sin verificar:** el comportamiento del Dock se leyó del código (`mac_effects`); está pendiente de una comprobación manual.

### Ajustes del dispositivo

**Ajustes del dispositivo** (barra de herramientas, menú Dispositivos o el botón de ajustes de Inicio) abre un cuadro con cuatro pestañas. Cada ajuste que ofrece "Igual que los ajustes globales" usa el valor global hasta que lo cambies; los que cambies solo afectan a este dispositivo.

| Pestaña | Contenido |
|---------|-----------|
| **Aplicaciones** | Resumen del estilo de Inicio y de las aplicaciones fijadas, y el botón **Ajustes de Inicio...** |
| **Notificaciones y llamadas** | Casillas **Mostrar en el ordenador las notificaciones de este teléfono** y **Mostrar en el ordenador las llamadas entrantes**. El estilo, la posición y el movimiento de los avisos están en los ajustes globales |
| **Pantalla y audio** | **Tamaño de la pantalla virtual** por modo (*Apps*, *Pantalla del teléfono*, *Escritorio virtual*) con tamaño (AnchoxAlto) y DPI (entre 72 y 640; vacío es automático); **Vídeo** (cómo se ve el vídeo en las ventanas, códec y si la pantalla se ajusta al tamaño de la ventana); **Tamaño por app** (por identificador de paquete); **Sonido de las ventanas de apps** |
| **Dispositivo** | Nombre, conexión, modelo e identificador; **Reconectar** y **Emparejar** / **Desemparejar**; **Reconectar automáticamente si se pierde la conexión**; **Restablecer los ajustes de este dispositivo...** (quita tamaños y opciones de vídeo, sonido y avisos; el nombre, el icono y el emparejamiento se mantienen) y **Olvidar dispositivo...** |

**Olvidar dispositivo** quita el dispositivo de la lista y borra su nombre, icono, emparejamiento, caché de iconos y lanzadores; la aplicación del teléfono no se desinstala. Si sigue conectado por USB, reaparece como un dispositivo nuevo y habrá que emparejarlo otra vez.

Opciones de **Vídeo en las ventanas**: *Escalar a la ventana* (el valor por defecto), *Centrado, tamaño real* y *Forzar una resolución grande* (experimental: usa el codificador por software del teléfono y puede dar calor, consumo y ventanas que no abren; al elegirlo FUP pide confirmación).

## Inicio (Launchpad) por dispositivo

Cada teléfono tiene su **Inicio**, un panel flotante con sus aplicaciones. Se abre con **Abrir Inicio** en la bandeja, con el botón **Inicio** de la barra de herramientas (Ctrl+Mayús+H), con un clic sencillo en el icono de la bandeja (abre el Inicio del dispositivo actual; si no hay ninguno, el centro de control) o con un lanzador nativo de Inicio (`fup://home?device=<serie>`).

Es una ventana emergente sin botón de cerrar: se cierra al hacer clic fuera, al pulsar Esc (si hay texto en el cuadro de búsqueda, la primera pulsación lo borra) y, por defecto, al abrir una aplicación. Escribe para buscar y pulsa Intro para abrir la primera coincidencia o la seleccionada; las flechas, Re Pág y Av Pág mueven la selección. Si el teléfono está sin conexión, muestra la última lista guardada con un aviso y un botón **Reconectar**.

### Estilos

El botón **Cambiar estilo de Inicio**, dentro del propio Inicio, cambia entre estos estilos al momento (la opción **Ajustes de Inicio...** de ese mismo menú abre los ajustes del dispositivo, en la pestaña **Aplicaciones**, donde está el botón **Ajustes de Inicio...** con el cuadro completo):

| Estilo | Descripción |
|--------|-------------|
| **Cuadrícula grande** | Iconos grandes centrados en la pantalla, como Launchpad. Es el estilo por defecto en macOS |
| **Menú compacto** | Aplicaciones fijadas arriba y una lista A-Z debajo, como el menú Inicio. Es el estilo por defecto en Windows. Con Tab se alterna entre las dos vistas |
| **Lista** | Un menú estrecho con favoritas y recientes primero. Es el estilo por defecto en Linux |
| **Búsqueda primero** | Solo un cuadro de búsqueda: escribe y pulsa Intro |

**Ajustes de Inicio** (por dispositivo) permite además cambiar el **Tamaño de iconos** (32 a 128; 96 por defecto), el **Orden** (De la A a la Z o Más recientes primero), **Mostrar nombres de las apps**, **Cerrar Inicio al abrir una app** (activado por defecto), **Quitar las apps fijadas** y **Borrar las recientes**. Se guardan hasta 12 aplicaciones recientes y 60 fijadas.

Con el botón derecho en una aplicación: **Abrir**, **Fijar en Inicio** / **Quitar de Inicio**, **Agregar lanzador** (si la plataforma admite lanzadores nativos) y **Copiar enlace**.

**Sin verificar:** el comportamiento de ventana emergente (cierre al hacer clic fuera, con Esc y al abrir una aplicación) se leyó del código; está pendiente de una prueba manual.

## Abrir aplicaciones como ventanas

1. Haz clic en una aplicación del centro de control o de Inicio (o abre un lanzador nativo).
2. FUP inicia scrcpy con una pantalla virtual nueva en el teléfono, arranca esa aplicación en ella y la muestra en una ventana del escritorio con el nombre de la aplicación. La ventana muestra solo la aplicación: sin barra de estado ni barra de navegación del teléfono.
3. Si la aplicación ya estaba abierta en una ventana, FUP lleva esa ventana al frente en lugar de abrir otra.
4. Para ir atrás, como no hay barra de navegación, haz clic derecho en la ventana o pulsa MOD+b (MOD es la tecla modificadora de scrcpy; por defecto Alt o Super izquierdo, según el sistema).
5. Cierra la ventana para cerrar el espejo. Si cierras la aplicación en el teléfono (o sales de ella), la ventana se cierra sola: FUP lo detecta consultando al teléfono cada pocos segundos, así que puede tardar unos instantes.

Cada aplicación tiene su ventana y su proceso; puedes tener varias abiertas a la vez. Con **Pantalla del dispositivo** puedes espejar la pantalla principal del teléfono, y **Abrir como pantalla del teléfono** abre una aplicación concreta en esa pantalla en lugar de una pantalla virtual. Al salir de FUP con ventanas abiertas, FUP pregunta si quieres terminarlas o mantenerlas.

Si scrcpy falla al arrancar, FUP muestra un mensaje de error con la última salida de scrcpy.

El tamaño de cada ventana sale, por orden, del tamaño de esa aplicación en los ajustes del dispositivo, del tamaño del dispositivo, del tamaño por defecto de los ajustes globales y, si no hay ninguno, de 1920x1080 (2560x1440 con *Forzar una resolución grande*). La densidad de píxeles (DPI) es la mitad de la del teléfono salvo que fijes un DPI propio en los ajustes del dispositivo.

## Ajustes globales (Archivo > Ajustes)

En macOS también está en el menú de la aplicación (⌘,).

- **Custom scrcpy path**, **Custom adb path**, **Custom scrcpy-server path**: solo hacen falta si quieres usar tus propias herramientas en lugar de las que gestiona FUP.
- **Coherence mode**: está activado por defecto. Cada aplicación se abre en su propia ventana, sobre una pantalla virtual del teléfono, y sin audio por ventana (el audio se activa con la acción **Audio** o en el ajuste **Sonido de las ventanas de apps** del dispositivo).
- **Custom default window size**: tamaño de ventana por defecto, en píxeles.
- **Video en las ventanas** (*Video in windows*): *Escalar a la ventana*, *Centrado, tamaño real* o *Forzar una resolución grande*.
- **Estilo de notificaciones** (*Notification style*): "Aviso con botones" (valor por defecto) o "Notificación del sistema". En macOS, la segunda usa el Centro de notificaciones del sistema, con botones y respuesta en línea (ver Notificaciones). En otros sistemas son mensajes de la bandeja, sin botones.
- **Abrir los ajustes de notificaciones de macOS...** (solo macOS): abre el panel del sistema donde se concede o se quita el permiso de FUP.
- **Posición de los avisos** (*Popup position*): Automática (arriba a la derecha en macOS y Linux; abajo a la derecha en Windows), Arriba a la derecha, Abajo a la derecha, Arriba a la izquierda o Abajo a la izquierda.
- **Reducir animaciones** (*Reduce motion*): Automática (sigue el ajuste del sistema donde FUP puede leerlo), Activado o Desactivado. Reducir animaciones quita el deslizamiento y los fundidos de los avisos.
- **Escuchar (experimental)** (*Listen (experimental)*): casilla, **activada por defecto**. Controla el audio de las llamadas en el ordenador (ver Llamadas).
- **Verificar herramientas...** y **Buscar actualizaciones de las herramientas automáticamente**: ver Primer arranque.

## Notificaciones

Cada notificación del teléfono aparece en el escritorio con el nombre de la aplicación, el texto y el icono de la aplicación. El icono llega antes que la notificación, por lo que el aviso no sale con un icono genérico.

Requisitos: acceso a notificaciones concedido en el teléfono, dispositivo conectado y autorizado, el teléfono emparejado y, en el panel de ajustes del dispositivo, la casilla **Mostrar en el ordenador las notificaciones de este teléfono** marcada (lo está por defecto). Sin ella, FUP recibe las notificaciones del teléfono pero no muestra ninguna.

### Avisos con botones

Con el estilo "Aviso con botones", el teléfono emparejado y el canal en vivo activo, cada notificación sale como una tarjeta en una esquina de la pantalla:

- Se muestran hasta 4 tarjetas a la vez; el resto espera en cola (hasta 20) y se indica con "+N más". Con cola, las tarjetas se ocultan antes (como máximo 4 segundos).
- Una tarjeta sin botones desaparece sola a los 6 segundos; con botones, a los 10; con un botón de respuesta, a los 15. El tiempo se detiene mientras el ratón está encima, mientras la tarjeta tiene el foco del teclado y mientras hay texto escrito en el campo de respuesta. Cuando una tarjeta desaparece sola, la notificación **sigue** en el teléfono.
- Si llega de nuevo la misma notificación (por ejemplo, un mensaje que se actualiza) la tarjeta se actualiza en su sitio; solo reaparece si el texto cambió.
- Las notificaciones continuas (reproductor de música, VPN...), los resúmenes de grupo y las notificaciones vacías no generan aviso.
- **Botones de acción**: la tarjeta muestra hasta 3 botones con los botones de la notificación original (por ejemplo "Marcar como leído"); el resto va en un menú "Más acciones". Pulsar un botón lo ejecuta en el teléfono y la tarjeta muestra el resultado. Si el teléfono no responde en 5 segundos, aparece un error.
- **Respuesta rápida**: si el botón admite respuesta (por ejemplo "Responder" en un mensaje), al pulsarlo aparece un campo de texto. Escribe y pulsa Intro o el botón de enviar. El texto admite cualquier carácter (hasta 4096). Con Esc cierras el campo y el texto se conserva 30 segundos si lo reabres. Si falla, el texto no se pierde.
- **Descartar (x)**: con el teléfono conectado, la (x) cierra el aviso y además descarta la notificación en el teléfono. Si el canal en vivo está caído, solo cierra el aviso (la notificación sigue en el teléfono). **Esc** cierra el aviso sin descartar la notificación; **Supr** (o Retroceso) la descarta en el teléfono.
- Cuando la notificación desaparece en el teléfono, la tarjeta se cierra sola. Si estabas escribiendo una respuesta, la tarjeta se queda con el texto "Eliminada en el teléfono" (*Cleared on the phone*) en lugar de desaparecer.
- Si el canal en vivo se cae mientras hay una tarjeta en pantalla, los botones se desactivan (con una explicación al pasar el ratón) y vuelven al reconectar. FUP no guarda órdenes pendientes.

Errores que puede mostrar la tarjeta: la notificación cambió o ya no existe en el teléfono, la acción ya no está disponible, Android rechazó la acción (ábrela en el teléfono), FUP necesita acceso a notificaciones en el teléfono, o el teléfono no respondió.

### Notificaciones nativas de macOS

Con el estilo "Notificación del sistema" en macOS, FUP usa el Centro de notificaciones del sistema (`UNUserNotificationCenter`):

- La primera vez, macOS pide permiso. Puedes cambiarlo después con **Abrir los ajustes de notificaciones de macOS...** en los ajustes globales.
- Cada notificación lleva el nombre de la aplicación como título, su texto, los botones de la notificación original y, si la acción admite respuesta, un campo de **respuesta en línea**. Con dos o más teléfonos conocidos, el subtítulo añade el nombre del dispositivo. Las notificaciones de una misma aplicación y teléfono se agrupan.
- Descartar la notificación en macOS también la descarta en el teléfono (si el canal en vivo está activo). Pulsar el cuerpo de la notificación abre el centro de control en ese dispositivo.
- Si la respuesta no se puede enviar, FUP lo avisa con otra notificación ("No se pudo enviar la respuesta a <dispositivo>. Abre FUP para intentarlo de nuevo.").
- Si macOS no entrega la notificación (permiso denegado o no disponible), FUP la muestra como aviso con botones y, si tampoco puede, como mensaje de la bandeja.

**Sin verificar:** la entrega de notificaciones nativas con una compilación firmada solo "ad hoc" puede fallar en macOS; no se comprobó la entrega, los botones ni la respuesta en línea de punta a punta.

### Cuándo se usa un mensaje de la bandeja

FUP usa el mensaje normal de la bandeja del sistema (sin botones) cuando el estilo elegido es "Notificación del sistema" en un sistema que no es macOS, cuando el teléfono no está emparejado o el canal en vivo está caído, cuando la notificación no trae identificador, o (en Windows) cuando el sistema indica que no admite avisos (pantalla completa, presentación o "No molestar"). Con **Pausar avisos de notificación** o con las notificaciones desactivadas para el dispositivo no sale nada.

macOS no deja a FUP leer el modo Concentración / No molestar, por eso existe la casilla de pausa.

## Llamadas

Con el teléfono emparejado y el canal en vivo activo, FUP avisa de las llamadas en el escritorio. Puedes desactivarlo para un dispositivo con la casilla **Mostrar en el ordenador las llamadas entrantes** (Ajustes del dispositivo > Notificaciones y llamadas).

- **Llamada entrante**: un panel fijo en la esquina muestra el nombre (si el teléfono lo conoce), el número y los botones **Rechazar** y **Contestar**. Intro contesta. Esc no hace nada, para que una llamada no se descarte por accidente. El panel se queda hasta que la llamada cambia de estado.
- **Llamada en curso o saliente**: el panel pasa a mostrar la duración y un botón **Colgar**. El cronómetro empieza cuando el escritorio ve por primera vez la llamada en curso, así que puede ir unos segundos por detrás de la duración real. Intro cuelga.
- **Llamada finalizada**: el panel muestra la duración final y se cierra a los 3 segundos.
- **Llamada perdida**: el panel indica "Llamada perdida" durante 10 segundos y después pasa a ser una notificación normal ("Llamada perdida de ...").
- Si el número o el nombre no están disponibles se muestra "Número oculto" o "Llamante desconocido". Si la causa es que falta el permiso de registro de llamadas, aparece un enlace **¿Por qué?** que abre el cuadro de permisos.
- Si el canal en vivo se cae durante una llamada, el panel se queda y los botones se desactivan hasta reconectar. Si al volver el teléfono ya no tiene la llamada, el panel se cierra.
- Las llamadas no tienen cola ni se pueden pausar con "Pausar avisos de notificación".

### Permisos de llamadas

Para ver quién llama y contestar desde el ordenador, la aplicación del teléfono necesita cuatro permisos de Android: estado del teléfono, registro de llamadas, contactos y contestar llamadas. Android los marca como peligrosos y FUP intenta concederlos solo al conectar (ver Permisos del teléfono) y, si faltan, ofrece el cuadro de permisos.

- La primera vez que un teléfono emparejado informa de que le faltan permisos, FUP muestra el cuadro **¿Permitir el control de llamadas en <teléfono>?** con los cuatro comandos `adb shell pm grant ...` y tres botones: **Conceder permisos** (los concede), **Ahora no** y **No volver a preguntar**. Se muestra una sola vez por teléfono, sea cual sea tu respuesta.
- Más tarde puedes abrirlo desde **Permisos de llamadas...** en la bandeja, desde el enlace **¿Por qué?** o desde el botón **Arreglar...** (*Fix...*) que aparece junto a los botones de la llamada cuando falta el permiso de contestar o Android lo rechazó.
- Si Android rechaza algún permiso, el cuadro lo indica y explica cómo concederlo a mano en el teléfono: Ajustes > Aplicaciones > FUP > Permisos. Si una opción aparece gris, en el menú de la aplicación hay que elegir "Permitir ajustes restringidos".
- Al conceder los permisos con éxito, FUP avisa a la aplicación del teléfono para que vuelva a informar de sus capacidades.
- Sin algún permiso, la función correspondiente falta: sin estado del teléfono no hay avisos de llamada; sin registro de llamadas, no hay número; sin contactos, no hay nombre; sin permiso de contestar, los botones de contestar, rechazar y colgar no funcionan.

### Audio de las llamadas

Con la casilla **Escuchar (experimental)** de los ajustes globales activada (lo está por defecto), FUP reproduce en el ordenador el audio de la llamada en cuanto esta pasa a estar en curso. Usa scrcpy con la fuente de audio `voice-call` del teléfono, que captura el audio de la llamada junto con el micrófono de la llamada, sin vídeo ni ventana. Mientras suena, el panel muestra "Escuchando. No puedes hablar." y el botón **Escuchar (experimental)** permite detenerlo o reanudarlo. La primera vez que lo activas con el botón en cada ejecución, FUP muestra un aviso: solo escucha cuando todos los participantes lo sepan, porque escuchar una llamada puede estar restringido por ley. Si desmarcas la casilla en los ajustes, el botón desaparece y el audio no se reproduce.

**No se puede hablar desde el ordenador.** El audio solo va del teléfono al ordenador: tú oyes la llamada, pero tu micrófono no llega a ella. Android no permite inyectar audio en una llamada celular y scrcpy no tiene canal de audio hacia el teléfono.

**Sin verificar:** si el teléfono entrega audio es algo que no se ha probado en un teléfono real; muchos teléfonos bloquean la captura del audio de las llamadas o entregan silencio. En ese caso FUP muestra "No se pudo capturar el audio de la llamada en este teléfono." (si la captura se cierra antes de 3 segundos).

Tampoco se ha probado en un teléfono real que Android permita conceder por adb los permisos restringidos (registro de llamadas, contestar llamadas) a una aplicación instalada con `adb install`, ni el funcionamiento de contestar, rechazar y colgar fuera del emulador.

## Lanzadores nativos

Permiten abrir una aplicación del teléfono, o el Inicio de un dispositivo, como si fuera una aplicación del ordenador. No se crea nada hasta que lo pides.

### macOS (verificado)

- **Dónde:** FUP crea un paquete `.app` por cada aplicación del teléfono en `~/Applications/Apps de FUP/<dispositivo>/` (tu carpeta personal, nunca en `/Applications`), con una subcarpeta por dispositivo con el nombre que le diste, y con el icono de la aplicación. Aparecen en Launchpad y Spotlight. El nombre de la carpeta raíz no se traduce, para que un cambio de idioma no la deje huérfana.
- **Crear:** **Agregar lanzador** en el menú contextual de una aplicación (centro de control o Inicio), **Agregar todos los lanzadores** en la bandeja o con el botón derecho en el fondo de la cuadrícula.
- **Quitar:** **Quitar lanzador** o **Quitar todos los lanzadores**. Solo se borra lo que FUP creó para ese dispositivo; cualquier otra cosa que haya en la carpeta no se toca, y las carpetas vacías se limpian.
- **Usar:** abre un lanzador desde Launchpad o Spotlight. Se abre FUP si no estaba en marcha y se muestra la aplicación del teléfono (sin mostrar el centro de control). Si FUP acaba de arrancar, espera hasta 20 segundos a que el teléfono envíe su lista de aplicaciones; el teléfono debe estar conectado.
- **Nombres repetidos:** si dos aplicaciones darían el mismo nombre, se desambigua con el paquete y luego con el id del dispositivo; nunca se reemplaza un lanzador de otro dispositivo.
- **Migración:** las versiones anteriores escribían en `~/Applications/FUP` (todo junto). Al crear lanzadores de un dispositivo, FUP mueve a su carpeta nueva los que reconoce como suyos para ese dispositivo.
- **Inicio:** existe un lanzador de Inicio por dispositivo (con el nombre y el icono del dispositivo) que abre su Inicio con `fup://home?device=<serie>`.

**Sin verificar:** en la interfaz actual no hay ningún botón que cree o quite el lanzador de Inicio (el código está en `MainWindow::addHomeLauncher`, que solo lo llama la ventana `DeviceCenter`, no accesible). Si ya existe, se actualiza con el nombre y el icono del dispositivo.

Los lanzadores usan el enlace `fup://launch?device=<serie>&pkg=<paquete>` (también puedes copiarlo con **Copiar enlace**). macOS lo asocia con FUP porque la aplicación `FUP.app` registra el esquema `fup`; si mueves o reemplazas `FUP.app`, abre la nueva copia una vez para que el sistema la vuelva a registrar. FUP abre la aplicación del enlace sin pedir confirmación y limita la frecuencia (un enlace de aplicación cada 2 segundos y uno de Inicio cada segundo).

### Linux y Windows (sin verificar)

El código incluye un escritor de lanzadores para cada sistema, pero **no se ha probado en Linux ni en Windows**:

- **Linux**: archivos `.desktop` en `~/.local/share/applications` y un manejador del esquema `fup://`.
- **Windows**: accesos directos `.lnk` en una carpeta propia "FUP" del menú Inicio.

Si los usas, trátalos como experimentales y comprueba que se crean, que abren la aplicación y que **Quitar todos los lanzadores** limpia lo creado.

## Qué muestra la bandeja

Un clic sencillo en el icono de la bandeja abre el Inicio del dispositivo actual (o el centro de control si no hay dispositivos); un doble clic abre el centro de control. Esto se leyó del código y no se probó en macOS, donde el sistema puede mostrar el menú en lugar de enviar ese clic. El menú de la bandeja contiene:

| Entrada | Qué hace |
|---------|----------|
| `<modelo> - <estado>` | Fila informativa por dispositivo (ver Emparejamiento) |
| Mostrar lanzador (*Show launcher*) | Abre el centro de control (es la acción por defecto) |
| Abrir Inicio | Abre el Inicio del dispositivo actual |
| Centro de control... | Abre el centro de control |
| Reconectar | Vuelve a conectar el dispositivo actual |
| Mostrar notificaciones | Trae al frente los avisos que estén en pantalla |
| Pausar avisos de notificación | Casilla. Mientras está marcada no aparece ningún aviso de notificación del teléfono (ni emergente ni mensaje de la bandeja). El icono de la bandeja lo indica en su descripción. No afecta a las llamadas. Se recuerda al reiniciar |
| Permisos de llamadas... | Abre el cuadro de permisos de llamadas del dispositivo actual |
| Agregar todos los lanzadores / Quitar todos los lanzadores | Crea o borra los lanzadores nativos del dispositivo actual (ver Lanzadores nativos); solo si la plataforma lo admite |
| Verificar herramientas... | Abre el asistente en la página de herramientas |
| Ajustes... | Solo fuera de macOS; en macOS está en el menú de la aplicación |
| Salir | Cierra FUP |

La bandeja también muestra mensajes breves, por ejemplo cuántos lanzadores se crearon o eliminaron. Si abres FUP una segunda vez, no se inicia otra copia: la que ya está en marcha muestra su ventana. Al salir con ventanas de scrcpy abiertas, FUP pregunta si quieres **Terminarlas**, **Mantenerlas** o **Cancelar**.

## Solución de problemas

### FUP dice que no encuentra adb o scrcpy

Abre **Verificar herramientas...** y descarga las que falten. Si prefieres las tuyas, indica su ruta en Ajustes (**Custom adb path**, **Custom scrcpy path**); comprueba con `which adb` y `which scrcpy` en una terminal. Una aplicación abierta desde Finder o el Dock tiene un `PATH` mínimo; FUP busca además en `/opt/homebrew/bin`, `/usr/local/bin` y `/usr/bin`. Si la descarga falla, el mensaje indica la causa (sin red, suma de comprobación distinta, falta de espacio...); reinténtalo con **Reintentar**.

### El puerto 44333 está ocupado

Al iniciar, FUP muestra el aviso "Could not listen on port 44333". Significa que otro programa usa ese puerto (a veces otra copia de FUP o un proceso anterior). Mientras tanto, las notificaciones y la lista de aplicaciones del teléfono no llegan. Cierra el programa que lo usa y reinicia FUP. Para ver qué proceso es: `lsof -i :44333`. El canal en vivo usa el puerto 44334 y se comprueba igual.

### El dispositivo aparece como "unauthorized"

Mira la pantalla del teléfono: debe haber una solicitud "¿Permitir la depuración USB?". Acéptala. Si no aparece, desconecta el cable, en Opciones de desarrollador usa "Revocar autorizaciones de depuración USB" y vuelve a conectar.

### El dispositivo aparece como "offline" o no aparece

Cambia de cable o de puerto USB, desbloquea el teléfono, y ejecuta `adb kill-server && adb devices`. Comprueba que el cable permite datos, no solo carga. Un dispositivo desconectado sigue en el centro de control con su última conexión.

### No llegan notificaciones

- Comprueba que **FUP** está activado en el acceso a notificaciones del teléfono.
- Mira el estado de emparejamiento: si dice "Sin emparejar" o "Emparejando...", usa **Emparejar este teléfono** o **Emparejar de nuevo**, y mantén el teléfono desbloqueado.
- Comprueba que no está marcada la casilla **Pausar avisos de notificación** y que la casilla **Mostrar en el ordenador las notificaciones de este teléfono** de los ajustes del dispositivo sigue marcada.
- Pulsa **Reconectar** (vuelve a crear el reenvío de puertos y reactiva el servicio de notificaciones).
- Si el teléfono ahorra batería de forma agresiva (muy habitual en Xiaomi), quita las restricciones de batería a FUP y permite el inicio automático.

### Las notificaciones salen sin botones

Eso pasa cuando FUP usa el mensaje de la bandeja o cuando el estilo "Notificación del sistema" no está en macOS: revisa que el estilo sea "Aviso con botones" (o "Notificación del sistema" en macOS), que el estado sea "Conectado" y que la aplicación del teléfono sea la versión 1.1.0 o posterior.

### Las notificaciones nativas de macOS no aparecen

Revisa el permiso en **Abrir los ajustes de notificaciones de macOS...** y que no esté activo un modo Concentración. Una compilación firmada solo "ad hoc" puede no entregarlas; en ese caso FUP vuelve al aviso con botones.

### No puedo contestar ni colgar llamadas

Abre **Permisos de llamadas...** en la bandeja y concede los permisos. Si Android los rechaza, consulta la sección Permisos de llamadas. Contestar necesita Android 8 o superior; rechazar y colgar, Android 9 o superior.

### No oigo el audio de la llamada

Comprueba que **Escuchar (experimental)** esté activado en los ajustes y que la llamada esté en curso. Muchos teléfonos bloquean la captura del audio de las llamadas o entregan silencio; no hay solución desde FUP.

### scrcpy da un error al abrir una aplicación

- Lee el texto del mensaje de error: contiene la última salida de scrcpy.
- Comprueba la versión en **Verificar herramientas...**: scrcpy y su servidor deben coincidir, y una versión antigua no admite las opciones de pantalla virtual.
- Algunas aplicaciones impiden mostrarse en una pantalla virtual o duplicarse. En ese caso no hay solución desde FUP.
- En Xiaomi puede hacer falta activar "Depuración USB (ajustes de seguridad)": sin ella, scrcpy no puede controlar el teléfono.

### La instalación del APK falla con `INSTALL_FAILED_USER_RESTRICTED`

Activa **Instalar vía USB** y **Depuración USB (ajustes de seguridad)** en las opciones de desarrollador (ver la sección de Xiaomi).

### Los lanzadores nativos no abren nada

- Asegúrate de que el teléfono está conectado y FUP está en marcha, y vuelve a intentarlo: tras abrir un lanzador FUP espera hasta 20 segundos a la lista de aplicaciones.
- En macOS, si lanzas `FUP.app` desde otra carpeta, ábrela una vez para que el sistema registre el esquema `fup://`.
- Vuelve a crear los lanzadores desde el menú contextual o la bandeja.

## Privacidad

- FUP no tiene cuentas, ni analítica, ni servidores propios. El servidor del escritorio solo escucha en `127.0.0.1` (puertos 44333 y 44334).
- Las notificaciones y los eventos de llamada viajan por el cable (adb) hasta tu ordenador y no salen de él. El audio de las llamadas se reproduce en tu ordenador y no se graba.
- **Conexiones a internet que hace el escritorio**, y solo estas:
  - Descargar `adb` desde `dl.google.com` y `scrcpy` desde `github.com/rsanjuan87/scrcpy`, y consultar a GitHub si hay herramientas nuevas (como mucho una vez cada 24 horas, desactivable en Ajustes). No se envían datos tuyos ni del teléfono.
  - Descargar el logotipo de la marca del teléfono desde `logoapi.sh` (una petición por marca, por ejemplo `samsung.com`, y se guarda en `<carpeta de datos>/brands`). La petición revela a ese servicio qué marca de teléfono usas, no el nombre ni el identificador del teléfono.

  La aplicación del teléfono no se conecta a internet para nada de esto: solo habla con FUP en tu ordenador.
- La clave de emparejamiento de cada teléfono se guarda en el archivo de configuración de FUP (`~/.config/org.santech.FUP`, con permisos solo para tu usuario) y en el almacenamiento privado de la aplicación del teléfono, excluido de las copias de seguridad. No se registra en ningún log.
- Los iconos de las aplicaciones y el fondo de pantalla del teléfono se guardan en la carpeta de caché de tu usuario, bajo `org.santech.fup` (en macOS, `~/Library/Caches/FUP`); puedes borrar esa carpeta a mano. **Archivo > Borrar caché** borra solo los iconos del dispositivo seleccionado.
- El nombre y el número de quien llama solo se leen si concedes los permisos de contactos y de registro de llamadas, y no se guardan.
- El fondo de pantalla se lee una vez, se reduce y se envía por el cable al escritorio, que lo usa solo para el icono del dispositivo.
