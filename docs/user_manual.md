# Manual de usuario de FUP

Versión 1.1.0.

FUP (FakeYourPhone) refleja tu teléfono Android en el escritorio: muestra sus notificaciones (con botones y respuesta rápida), avisa de las llamadas y abre sus aplicaciones en ventanas propias del escritorio.

Se compone de dos partes:

- La aplicación de escritorio (bandeja del sistema), hecha con Qt.
- La aplicación complementaria para Android (APK), que envía las notificaciones, los eventos de llamada y la lista de aplicaciones.

La interfaz de FUP en el escritorio sigue el idioma del sistema (inglés o español). En este manual los textos de la interfaz aparecen en español con el original en inglés entre paréntesis cuando ayuda a encontrarlos.

## Qué necesitas

- Un ordenador con macOS (es la plataforma probada). En Windows y Linux la aplicación compila, pero no se ha comprobado allí; los lanzadores nativos de esas dos plataformas existen en el código y **no están verificados** (ver la sección de lanzadores nativos).
- Un teléfono Android 7.0 o superior (API 24). Contestar llamadas desde el escritorio necesita Android 8 o superior, y rechazar o colgar, Android 9 o superior.
- Un cable USB (o adb por red ya configurado).
- En el ordenador, las herramientas `adb` y `scrcpy`. En macOS con Homebrew:

  ```
  brew install scrcpy android-platform-tools
  ```

## Instalar la aplicación de Android

1. En el teléfono, activa la depuración USB (ver la sección siguiente).
2. Conecta el teléfono al ordenador y acepta la solicitud "¿Permitir la depuración USB?" que aparece en la pantalla.
3. Instala el APK desde el ordenador:

   ```
   adb install -r app-debug.apk
   ```

   Si hay varios dispositivos conectados, indica el tuyo con `adb -s <número_de_serie> install -r app-debug.apk`. Los dispositivos conectados se listan con `adb devices`.
4. Abre la aplicación **FUP** en el teléfono (la aplicación de escritorio también intenta abrirla al conectar).

### Conceder el acceso a notificaciones

FUP necesita el permiso de acceso a notificaciones para poder enviarlas al escritorio.

1. Abre FUP en el teléfono y usa el botón que lleva a la configuración de acceso a notificaciones. También puedes ir a mano: Ajustes > Notificaciones > Acceso a notificaciones (el nombre exacto cambia según el fabricante).
2. Activa **FUP**.
3. Android muestra una advertencia sobre lo que puede leer la aplicación; acéptala solo si quieres usar las notificaciones espejo.

En el teléfono, FUP también pide permiso para mostrar sus propias notificaciones (Android 13 o superior). El escritorio lo concede automáticamente a través de adb al conectar.

## Activar la depuración USB

1. Ajustes > Acerca del teléfono. Toca varias veces el número de compilación (o la versión de MIUI / HyperOS) hasta que aparezca el mensaje de que eres desarrollador.
2. Ajustes > Opciones de desarrollador (en algunos teléfonos está dentro de "Ajustes adicionales").
3. Activa **Depuración USB**.
4. Conecta el cable. En la pantalla del teléfono aparece la solicitud de autorización del ordenador. Marca "Permitir siempre desde este ordenador" y acepta.

### Xiaomi (MIUI / HyperOS)

En estos teléfonos hay dos opciones adicionales que hay que activar, o la instalación del APK falla con `INSTALL_FAILED_USER_RESTRICTED`:

- **Instalar vía USB**
- **Depuración USB (ajustes de seguridad)**

Las dos están en Opciones de desarrollador. Es posible que el sistema te pida iniciar sesión con una cuenta Xiaomi y que exija tener una tarjeta SIM o datos móviles activos para activarlas. Después de activarlas, vuelve a ejecutar `adb install`.

**Sin verificar:** FUP todavía no se ha probado de punta a punta en un teléfono Xiaomi real, justo por esta restricción. Todo lo descrito en este manual se comprobó en un emulador o se leyó del código; el comportamiento en tu teléfono (sobre todo notificaciones con botones, permisos de llamadas y captura de audio) puede variar.

## Conectar el teléfono

1. Inicia FUP en el ordenador. Aparece un icono en la bandeja del sistema (barra de menús en macOS).
2. Conecta el teléfono por USB. FUP detecta el dispositivo, prepara el reenvío de puertos (`adb reverse`), envía al teléfono su clave de emparejamiento, pide a la aplicación del teléfono su lista de aplicaciones y comienza a recibir notificaciones.
3. En la ventana de FUP, elige el dispositivo en el selector si tienes más de uno. El icono junto al nombre indica el estado de adb:
   - *device*: conectado y autorizado.
   - *unauthorized*: falta aceptar la solicitud de depuración USB en el teléfono.
   - *offline*: el teléfono no responde (desconecta y vuelve a conectar el cable).
   - *recovery*, *sideload*, *permissions*: modos especiales de adb; FUP no puede trabajar en ellos.

Si algo se queda a medias, usa **Reconectar** en el menú de la bandeja, o **Reload list** (F5) en la ventana.

## Emparejamiento

Para que solo tu teléfono pueda enviar notificaciones al escritorio, FUP genera una clave (token) por dispositivo y la entrega a la aplicación del teléfono por adb. No tienes que escribir nada: ocurre solo cada vez que conectas el teléfono, así que reinstalar la aplicación o borrar sus datos se arregla reconectando.

El estado aparece en dos sitios: una franja bajo el selector de dispositivos en la ventana principal (con un botón de acción a la derecha) y una fila al inicio del menú de la bandeja con el formato `<modelo> - <estado>`.

| Estado | Qué significa | Botón |
|--------|---------------|-------|
| Conectado (*Connected*) | Emparejado y con el canal en vivo activo. Notificaciones con botones y control de llamadas disponibles | Desemparejar (*Unpair*) |
| Emparejado, reconectando... (*Paired, reconnecting...*) | El teléfono está emparejado pero el canal en vivo está caído; FUP reintenta | Emparejar de nuevo (*Pair again*) |
| Emparejando... (*Pairing...*) | FUP envió la clave y espera la confirmación del teléfono. Mantenlo conectado y desbloqueado | Emparejar de nuevo (*Pair again*) |
| Sin emparejar (*Not paired*) | Las notificaciones de este teléfono no se muestran hasta emparejarlo | Emparejar este teléfono (*Pair this phone*) |
| Aplicación del teléfono antigua (limitada) | La aplicación del teléfono es de una versión anterior: sin botones ni llamadas. Actualiza el APK | ninguno |

- **Emparejar de nuevo** y **Emparejar este teléfono** vuelven a enviar la clave al teléfono.
- **Desemparejar** avisa primero al teléfono (que borra su clave y deja de reintentar), borra la clave en el escritorio y cierra el canal en vivo. FUP no vuelve a emparejar el teléfono por su cuenta: hasta que pulses **Emparejar de nuevo** o vuelvas a conectar el cable, queda sin emparejar.
- En el teléfono, la pantalla de FUP muestra "Not paired: connect the phone to FUP on the desktop" mientras no está emparejado; mientras tanto la aplicación no envía notificaciones.

**Sin verificar:** el estado "Aplicación del teléfono antigua (limitada)" aparece cuando llega una petición sin contrato ni clave después de enviar la clave (deducido del código, no probado). Tampoco se probó en un teléfono real el efecto exacto de Desemparejar sobre un teléfono que ya tiene la clave.

## Qué muestra la bandeja

Al hacer clic en el icono de la bandeja se abre su menú:

| Entrada | Qué hace |
|---------|----------|
| `<modelo> - <estado>` | Fila informativa por dispositivo (ver Emparejamiento) |
| Mostrar notificaciones (*Show notifications*) | Trae al frente los avisos que estén en pantalla |
| Pausar avisos de notificación (*Pause notification popups*) | Casilla. Mientras está marcada no aparece ningún aviso de notificación del teléfono (ni emergente ni mensaje de la bandeja). El icono de la bandeja lo indica en su descripción. No afecta a las llamadas. Se recuerda al reiniciar |
| Permisos de llamadas... (*Call permissions...*) | Abre el cuadro de permisos de llamadas del dispositivo actual |
| Reconectar | Vuelve a conectar el dispositivo seleccionado |
| Mostrar Lanzador | Muestra la ventana con las aplicaciones del teléfono |
| Crear lanzadores nativos | Crea un lanzador por cada aplicación del teléfono (ver Lanzadores nativos) |
| Quitar lanzadores nativos | Borra los lanzadores que creó FUP para ese dispositivo |
| Salir | Cierra FUP |

Las dos entradas de lanzadores nativos solo aparecen si la plataforma lo admite. La bandeja también muestra mensajes breves, por ejemplo cuántos lanzadores se crearon o eliminaron. Si abres FUP una segunda vez, no se inicia otra copia: la que ya está en marcha muestra su ventana (comportamiento leído del código, no probado a mano).

## La ventana principal

- Arriba, el selector de dispositivos y debajo la franja de estado de emparejamiento.
- En el centro, una cuadrícula con los iconos de las aplicaciones del teléfono. Un clic abre la aplicación.
- Menús:
  - **File**: Settings, Clear cache (su efecto no se comprobó), Exit.
  - **Devices**: Reload list y el submenú **Cast** (Device screen, Virtual screen desktop size, Audio, Notifications, Device settings).
  - **Help**: About.

### Ajustes (File > Settings)

- **Custom scrcpy path**, **Custom adb path**, **Custom scrcpy-server path**: solo hacen falta si las herramientas no están en las carpetas habituales.
- **Coherence mode**: está activado por defecto. Cada aplicación se abre en su propia ventana, sobre una pantalla virtual del teléfono, y sin audio por ventana (el audio se activa aparte con **Cast > Audio**).
- **Custom default window size**: tamaño de ventana por defecto, en píxeles.
- **Estilo de notificaciones** (*Notification style*): "Aviso con botones" (valor por defecto) o "Notificación del sistema". Con la segunda opción las notificaciones salen como mensajes de la bandeja del sistema, sin botones.
- **Posición de los avisos** (*Popup position*): Automática (arriba a la derecha en macOS y Linux; abajo a la derecha en Windows), Arriba a la derecha, Abajo a la derecha, Arriba a la izquierda o Abajo a la izquierda.
- **Reducir animaciones** (*Reduce motion*): Automática (sigue el ajuste del sistema donde FUP puede leerlo), Activado o Desactivado. Reducir animaciones quita el deslizamiento y los fundidos de los avisos.
- **Escuchar (experimental)** (*Listen (experimental)*): casilla, desactivada por defecto. Muestra el botón de escuchar las llamadas (ver Llamadas).

## Notificaciones

Cada notificación del teléfono aparece en el escritorio con el nombre de la aplicación, el texto y el icono de la aplicación. El icono llega antes que la notificación, por lo que el aviso no sale con un icono genérico.

Requisitos: acceso a notificaciones concedido en el teléfono, dispositivo conectado y autorizado, y el teléfono emparejado.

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

### Cuándo se usa un mensaje de la bandeja

FUP usa el mensaje normal de la bandeja del sistema (sin botones) cuando el estilo elegido es "Notificación del sistema", cuando el teléfono no está emparejado o el canal en vivo está caído, cuando la notificación no trae identificador, o (en Windows) cuando el sistema indica que no admite avisos (pantalla completa, presentación o "No molestar"). Con **Pausar avisos de notificación** no sale nada.

macOS no deja a FUP leer el modo Concentración / No molestar, por eso existe la casilla de pausa.

## Llamadas

Con el teléfono emparejado y el canal en vivo activo, FUP avisa de las llamadas en el escritorio.

- **Llamada entrante**: un panel fijo en la esquina muestra el nombre (si el teléfono lo conoce), el número y los botones **Rechazar** y **Contestar**. Intro contesta. Esc no hace nada, para que una llamada no se descarte por accidente. El panel se queda hasta que la llamada cambia de estado.
- **Llamada en curso o saliente**: el panel pasa a mostrar la duración y un botón **Colgar**. El cronómetro empieza cuando el escritorio ve por primera vez la llamada en curso, así que puede ir unos segundos por detrás de la duración real. Intro cuelga.
- **Llamada finalizada**: el panel muestra la duración final y se cierra a los 3 segundos.
- **Llamada perdida**: el panel indica "Llamada perdida" durante 10 segundos y después pasa a ser una notificación normal ("Missed call from ...").
- Si el número o el nombre no están disponibles se muestra "Número oculto" o "Llamante desconocido". Si la causa es que falta el permiso de registro de llamadas, aparece un enlace **¿Por qué?** que abre el cuadro de permisos.
- Si el canal en vivo se cae durante una llamada, el panel se queda y los botones se desactivan hasta reconectar. Si al volver el teléfono ya no tiene la llamada, el panel se cierra.
- Las llamadas no tienen cola ni se pueden pausar con "Pausar avisos de notificación".

### Permisos de llamadas

Para ver quién llama y contestar desde el ordenador, la aplicación del teléfono necesita cuatro permisos de Android: estado del teléfono, registro de llamadas, contactos y contestar llamadas. Android los marca como peligrosos y FUP puede concederlos por adb.

- La primera vez que un teléfono emparejado informa de que le faltan permisos, FUP muestra el cuadro **¿Permitir el control de llamadas en <teléfono>?** con los cuatro comandos `adb shell pm grant ...` y tres botones: **Conceder permisos** (los concede), **Ahora no** y **No volver a preguntar**. Se muestra una sola vez por teléfono, sea cual sea tu respuesta.
- Más tarde puedes abrirlo desde **Permisos de llamadas...** en la bandeja, desde el enlace **¿Por qué?** o desde el botón **Arreglar...** (*Fix...*) que aparece junto a los botones de la llamada cuando falta el permiso de contestar o Android lo rechazó.
- Si Android rechaza algún permiso, el cuadro lo indica y explica cómo concederlo a mano en el teléfono: Ajustes > Aplicaciones > FUP > Permisos. Si una opción aparece gris, en el menú de la aplicación hay que elegir "Permitir ajustes restringidos".
- Al conceder los permisos con éxito, FUP avisa a la aplicación del teléfono para que vuelva a informar de sus capacidades.
- Sin algún permiso, la función correspondiente falta: sin estado del teléfono no hay avisos de llamada; sin registro de llamadas, no hay número; sin contactos, no hay nombre; sin permiso de contestar, los botones de contestar, rechazar y colgar no funcionan.

### Escuchar la llamada (experimental)

Si activas **Escuchar (experimental)** en los ajustes, durante una llamada en curso aparece el botón **Escuchar (experimental)**. Reproduce en el ordenador el audio de la llamada que captura el teléfono, solo en un sentido: tú oyes la llamada, pero la otra persona no te oye, y no se puede hablar desde el ordenador. La primera vez en cada ejecución FUP muestra un aviso: solo escucha cuando todos los participantes lo sepan, porque escuchar una llamada puede estar restringido por ley.

**Sin verificar:** si el teléfono entrega audio es algo que no se ha probado en un teléfono real; muchos teléfonos bloquean la captura del audio de las llamadas o entregan silencio. En ese caso FUP muestra "Could not capture call audio on this phone." (no se pudo capturar el audio de la llamada en este teléfono).

Tampoco se ha probado en un teléfono real que Android permita conceder por adb los permisos restringidos (registro de llamadas, contestar llamadas) a una aplicación instalada con `adb install`, ni el funcionamiento de contestar, rechazar y colgar fuera del emulador.

## Abrir aplicaciones como ventanas

1. Haz clic en una aplicación de la cuadrícula.
2. FUP inicia scrcpy con una pantalla virtual nueva en el teléfono, arranca esa aplicación en ella y la muestra en una ventana del escritorio con el nombre de la aplicación. La ventana muestra solo la aplicación: sin barra de estado ni barra de navegación del teléfono.
3. Si la aplicación ya estaba abierta en una ventana, FUP lleva esa ventana al frente en lugar de abrir otra.
4. Para ir atrás, como no hay barra de navegación, haz clic derecho en la ventana o pulsa MOD+b (MOD es la tecla modificadora de scrcpy; por defecto Alt o Super izquierdo, según el sistema).
5. Cierra la ventana para cerrar el espejo. Si cierras la aplicación en el teléfono (o sales de ella), la ventana se cierra sola: FUP lo detecta consultando al teléfono cada pocos segundos, así que puede tardar unos instantes.

Cada aplicación tiene su ventana y su proceso; puedes tener varias abiertas a la vez. Con **Cast > Device screen** puedes espejar la pantalla principal del teléfono.

Si scrcpy falla al arrancar, FUP muestra un mensaje de error con la última salida de scrcpy.

## Lanzadores nativos

Permiten abrir una aplicación del teléfono como si fuera una aplicación del ordenador. No se crea nada hasta que eliges **Crear lanzadores nativos** en la bandeja.

### macOS (verificado)

**Crear**: FUP crea un paquete `.app` por cada aplicación del teléfono en `~/Applications/FUP` (tu carpeta personal, nunca en `/Applications`), con el icono de la aplicación. Aparecen en Launchpad y Spotlight.

**Usar**: abre un lanzador desde Launchpad o Spotlight. Se abre FUP si no estaba en marcha y se muestra la aplicación del teléfono. Si FUP acaba de arrancar, espera hasta 20 segundos a que el teléfono envíe su lista de aplicaciones; el teléfono debe estar conectado.

**Quitar**: **Quitar lanzadores nativos** borra solo los que FUP creó para el dispositivo seleccionado. Cualquier otra cosa que haya en `~/Applications/FUP` no se toca.

Los lanzadores usan el enlace `fup://launch?device=<serie>&pkg=<paquete>`. macOS lo asocia con FUP porque la aplicación `FUP.app` registra el esquema `fup`; si mueves o reemplazas `FUP.app`, abre la nueva copia una vez para que el sistema la vuelva a registrar.

### Linux y Windows (sin verificar)

El código incluye un escritor de lanzadores para cada sistema, pero **no se ha probado en Linux ni en Windows**:

- **Linux**: archivos `.desktop` en `~/.local/share/applications` y un manejador del esquema `fup://`.
- **Windows**: accesos directos `.lnk` en una carpeta propia "FUP" del menú Inicio.

Si los usas, trátalos como experimentales y comprueba que se crean, que abren la aplicación y que **Quitar lanzadores nativos** limpia lo creado.

## Solución de problemas

### FUP dice que no encuentra adb (sobre todo al abrirlo desde Finder o el Dock)

Una aplicación abierta desde Finder o el Dock tiene un `PATH` mínimo. FUP busca `adb` y `scrcpy` además en `/opt/homebrew/bin`, `/usr/local/bin` y `/usr/bin`. Si los instalaste en otro sitio, ve a File > Settings e indica la ruta en **Custom adb path** y **Custom scrcpy path**. Comprueba en una terminal con `which adb` y `which scrcpy`. Instálalos con `brew install scrcpy android-platform-tools` si faltan.

### El puerto 44333 está ocupado

Al iniciar, FUP muestra el aviso "Could not listen on port 44333". Significa que otro programa usa ese puerto (a veces otra copia de FUP o un proceso anterior). Mientras tanto, las notificaciones y la lista de aplicaciones del teléfono no llegan. Cierra el programa que lo usa y reinicia FUP. Para ver qué proceso es: `lsof -i :44333`. El canal en vivo usa el puerto 44334 y se comprueba igual.

### El dispositivo aparece como "unauthorized"

Mira la pantalla del teléfono: debe haber una solicitud "¿Permitir la depuración USB?". Acéptala. Si no aparece, desconecta el cable, en Opciones de desarrollador usa "Revocar autorizaciones de depuración USB" y vuelve a conectar.

### El dispositivo aparece como "offline" o no aparece

Cambia de cable o de puerto USB, desbloquea el teléfono, y ejecuta `adb kill-server && adb devices`. Comprueba que el cable permite datos, no solo carga.

### No llegan notificaciones

- Comprueba que **FUP** está activado en el acceso a notificaciones del teléfono.
- Mira el estado de emparejamiento: si dice "Sin emparejar" o "Emparejando...", usa **Emparejar este teléfono** o **Emparejar de nuevo**, y mantén el teléfono desbloqueado.
- Comprueba que no está marcada la casilla **Pausar avisos de notificación**.
- Pulsa **Reconectar** en el menú de la bandeja (vuelve a crear el reenvío de puertos y reactiva el servicio de notificaciones).
- Si el teléfono ahorra batería de forma agresiva (muy habitual en Xiaomi), quita las restricciones de batería a FUP y permite el inicio automático.

### Las notificaciones salen sin botones

Eso pasa cuando FUP usa el mensaje de la bandeja: revisa que el estilo sea "Aviso con botones", que el estado sea "Conectado" y que la aplicación del teléfono sea la versión 1.1.0 o posterior.

### No puedo contestar ni colgar llamadas

Abre **Permisos de llamadas...** en la bandeja y concede los permisos. Si Android los rechaza, consulta la sección Permisos de llamadas. Contestar necesita Android 8 o superior; rechazar y colgar, Android 9 o superior.

### scrcpy da un error al abrir una aplicación

- Lee el texto del mensaje de error: contiene la última salida de scrcpy.
- Comprueba la versión con `scrcpy --version`. FUP usa el scrcpy oficial (5.1 en el equipo de desarrollo) y sus opciones de pantalla virtual; una versión antigua no las admite.
- Algunas aplicaciones impiden mostrarse en una pantalla virtual o duplicarse. En ese caso no hay solución desde FUP.
- En Xiaomi puede hacer falta activar "Depuración USB (ajustes de seguridad)": sin ella, scrcpy no puede controlar el teléfono.

### La instalación del APK falla con `INSTALL_FAILED_USER_RESTRICTED`

Activa **Instalar vía USB** y **Depuración USB (ajustes de seguridad)** en las opciones de desarrollador (ver la sección de Xiaomi).

### Los lanzadores nativos no abren nada

- Asegúrate de que el teléfono está conectado y FUP está en marcha, y vuelve a intentarlo: tras abrir un lanzador FUP espera hasta 20 segundos a la lista de aplicaciones.
- En macOS, si lanzas `FUP.app` desde otra carpeta, ábrela una vez para que el sistema registre el esquema `fup://`.
- Vuelve a crear los lanzadores desde el menú de la bandeja.

## Privacidad

- FUP no usa servicios en la nube. El servidor del escritorio solo escucha en `127.0.0.1` (puertos 44333 y 44334).
- Las notificaciones y los eventos de llamada viajan por el cable (adb) hasta tu ordenador y no salen de él.
- La clave de emparejamiento de cada teléfono se guarda en el archivo de configuración de FUP (`~/.config/org.santech.FUP`, con permisos solo para tu usuario) y en el almacenamiento privado de la aplicación del teléfono, excluido de las copias de seguridad. No se registra en ningún log.
- Los iconos de las aplicaciones se guardan en la carpeta de caché de tu usuario, bajo `org.santech.fup` (en macOS, `~/Library/Caches/FUP`); puedes borrar esa carpeta a mano. (La entrada File > Clear cache no se comprobó y puede no borrarla.)
- El nombre y el número de quien llama solo se leen si concedes los permisos de contactos y de registro de llamadas, y no se guardan.
