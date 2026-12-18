# Centro de control como pantalla principal de FUP

Documento de diseño del Centro de control (Qt Widgets, C++17, qmake, Qt 5.15). Complementa y, donde se indica,
sustituye a `docs/design_system_fup.md` (sistema de diseño, kit `app/ui/`) y a `docs/design_desktop_ui.md`
(lógica, estados y textos). La implementación actual usa la estructura actualizada de §1.2–1.4; los detalles no
implementados en otras secciones siguen siendo propuesta, no comportamiento garantizado.

Estado de partida revisado antes de escribir:

- `docs/project_agents.md` no tiene sección propia de tomas; solo rigen el diseño del sistema y los
  documentos citados.
- Ya estaba cubierto: Centro de control como ventana secundaria con maestro-detalle (8 de
  `design_desktop_ui.md`), tarjetas de 264 x 168 con degradado neutro y inspector lateral (6.3 de
  `design_system_fup.md`), página de ajustes por dispositivo con barra lateral de secciones (10.2), barra lateral
  de dispositivos en la ventana principal (6.1), botón Inicio junto a los modos (11), `HomeWindow` con tres
  estilos (7).
- En el árbol ya existen `device_center.*`, `device_card_widget.*`, `device_profiles.*`,
  `device_settings_panel.*`, `launchpad_*` y el kit `app/ui/` (`fup_card`, `fup_badge`, `fup_segmented`,
  `spring_animation`, `mac_effects.h`...). Este documento no asume su contenido interno: valeria-A decide qué se
  reutiliza.
- Lo nuevo de este documento: el Centro de control pasa a ser la ventana principal; la ventana principal
  actual se convierte en la pestaña «Inicio» de la vista de un dispositivo; la tarjeta de dispositivo gana
  fondo de pantalla, logo de marca y nombre/identificador; ciclo de vida de ventana y Dock; Launchpad como
  popup tipo menú; notificaciones nativas con acciones en macOS.

La estructura revisada de §1.2–1.4 ya está implementada y compilada en el checkout principal. El resto del documento
conserva decisiones y propuestas anteriores; los puntos que dependen de Qt/macOS/Android aún no verificados siguen
marcados en §10.

## 0. Vocabulario

Un solo nombre por cosa, en el código, en los textos y en la conversación:

| Término | Qué es |
|---|---|
| Centro de control | La ventana principal de FUP: lista permanente de dispositivos y panel principal del dispositivo seleccionado |
| Lista de dispositivos | Panel lateral permanente del Centro de control: lista de tarjetas |
| Vista de dispositivo | Cabecera y contenido de Inicio del dispositivo seleccionado; los ajustes se abren en un diálogo |
| Inicio | El contenido principal de la vista del dispositivo (rejilla de apps); no tiene pestaña propia ni es el Launchpad |
| Launchpad | El popup tipo menú que lista las apps de un dispositivo (hoy `HomeWindow`, «Inicio» en `design_desktop_ui.md` 7). Los ids `home.*` existentes se conservan; solo cambia el nombre visible: «Launchpad» (decisión abierta 1) |
| Área de notificación | Icono de FUP en la barra de menús (macOS), bandeja del sistema (Windows) o panel (Linux) |

## 1. Arquitectura de información

### 1.1 Mapa

```
 FUP (proceso, siempre vivo mientras no se salga)
  |
  +-- Área de notificación ........ icono, menú, clic = Launchpad
  |
  +-- Launchpad (popup anclado) ... apps de un dispositivo, sin ventana principal
  |
  +-- Centro de control (ventana) . se abre solo cuando el usuario lo pide
        |
        +-- Lista fija de dispositivos (panel izquierdo)
        |     +-- seleccionar tarjeta -> actualiza el panel principal
        |     +-- «Agregar dispositivo» -> asistente en la página Teléfono
        |     +-- Ajustes globales (engranaje, Cmd/Ctrl+,)
        |
        +-- Panel principal del dispositivo (derecha)
              +-- cabecera, búsqueda y contenido de Inicio (sin pestaña)
              +-- configuración del dispositivo (diálogo desde el engranaje)
                    +-- Apps
                    +-- Notificaciones y llamadas
                    +-- Pantalla y audio
                    +-- Dispositivo
```

Abrir FUP desde cero (Finder, Spotlight, menú Inicio, segunda instancia) muestra la Lista de dispositivos. Con
un solo dispositivo la lista no se salta: es predecible y es donde se ve el estado de un vistazo (decisión abierta 2).

### 1.2 Centro de control maestro-detalle

La ventana abre mostrando la lista de dispositivos a la izquierda y el dispositivo seleccionado a la derecha; la
lista no se sustituye al seleccionar uno. En el primer show, el tamaño objetivo es 1080 x 700 (respetando los
límites de pantalla).

```
+----------------------------------------------------------------------------------+
| [Actualizar] [Ajustes globales]          [pantalla] [audio] [avisos] [Launchpad] [⚙] |
|----------------------------------------------------------------------------------|
| Dispositivos     | (logo) Redmi Note 11 Pro 5G             id del dispositivo       |
| [Agregar] [Ajustes] |                                         ✓ Conectado              |
| [tarjeta USB]   |---------------------------------------------------------------|
| [tarjeta Wi-Fi] | Search apps                                                    |
|                 |                                                               |
|                 |                       cuadrícula de apps                       |
+----------------------------------------------------------------------------------+
```

La barra superior separa las acciones globales a la izquierda (actualizar dispositivos y Ajustes globales) de las
acciones del dispositivo a la derecha (pantalla, audio, notificaciones, Launchpad y configuración). Un espacio
flexible mantiene ambos grupos separados.

La barra lateral tiene 310 px de ancho. Su cabecera contiene «Dispositivos», «Agregar dispositivo» y «Ajustes»;
la lista usa tarjetas de 72 px, ordenadas con conectados primero y por última conexión después. Cada fila muestra
icono, nombre, transporte/emparejamiento, última actividad y estado. La tarjeta elegida se resalta sin ocultar las
demás.

El panel derecho muestra nombre, id como subtítulo e indicador de conexión; debajo quedan la búsqueda y el contenido
de Inicio directamente (sin pestaña). El diálogo de configuración del dispositivo se abre desde el engranaje a la
derecha y contiene cuatro pestañas: Apps, Notificaciones y llamadas, Pantalla y audio y Dispositivo.

Sin dispositivos conocidos, la lista muestra el estado vacío y el panel derecho invita a seleccionar o agregar un
dispositivo. Las acciones conservan nombres accesibles y estados deshabilitados claros cuando no hay un dispositivo
conectado.

### 1.3 Vista de dispositivo: estructura

Al pulsar una tarjeta, la lista sale y entra la vista con la transición de empuje de `FupStack` (3.5: -80 px /
+80 px, un solo resorte `default`; hacia atrás se invierte). Movimiento reducido: fundido cruzado de 150 ms. La
ventana no cambia de tamaño.

```
+----------------------------------------------------------------------------------+
| (logo) Redmi Note 11 Pro 5G             112edd2b1a3b · USB · Emparejado  ●  [⚙]  |
|----------------------------------------------------------------------------------|
| [⌕ Search apps]                                                                  |
|                                                                                   |
|                         cuadrícula de aplicaciones                                |
+----------------------------------------------------------------------------------+
```

La lista de dispositivos permanece visible en el panel izquierdo. Seleccionar una tarjeta cambia el contenido
principal de la derecha; no abre una página separada ni añade una pestaña Inicio. El engranaje de dispositivo
abre un diálogo de configuración.

(Los glifos de la ilustración son orientativos; los iconos reales son los de plantilla de 4.7, sin emoji.)

Cabecera del panel derecho: identidad del dispositivo con nombre, id como subtítulo e indicador textual de estado.
La búsqueda de aplicaciones va en una fila propia debajo; la cuadrícula ocupa el espacio restante. No hay navegación
con pestañas en esta vista ni una página independiente para Inicio.

Las opciones por dispositivo se abren desde el engranaje de dispositivo de la barra superior. El diálogo usa cuatro
pestañas, en este orden: Apps, Notificaciones y llamadas, Pantalla y audio y Dispositivo. La barra global mantiene
sus controles a la izquierda; las acciones específicas del dispositivo, incluido el engranaje, quedan a la derecha.

Fondo del contenido principal: `background`; la cuadrícula de apps no se presenta como un formulario. Las páginas del
diálogo agrupan sus controles en `groupedBackground` con grupos de `FupCard` de filas de 44 (4.3 del sistema), como
Ajustes del Sistema.

Si el dispositivo desaparece (se olvida desde otra ventana), la vista vuelve a la lista con la misma transición
y un `FupToast` «%1 ya no está en la lista». Si pasa a «sin conexión», la vista no cierra nada: cambian el punto, el
texto y, en Inicio, el estado vacío o el aviso de 7.3.

### 1.4 Contenido principal y pestañas de configuración

Los controles del diálogo reutilizan las claves y reglas de herencia global/dispositivo de 10.2 de
`design_system_fup.md` (valor por dispositivo en `devices/<id>/...`, cae al global, enlace «Usar el valor general»
y badge «General»).

**Contenido principal (Inicio).** No tiene pestaña propia. Es el contenido de la ventana principal actual: sin combo
de dispositivos, sin botón Inicio/Launchpad dentro del contenido y sin acción de recargar la lista de dispositivos.
La búsqueda, la cuadrícula, sus estados vacíos y los atajos de teclado permanecen. La acción de refrescar apps sigue
disponible desde el menú contextual y Cmd/Ctrl+R.

**Apps.** Gestiona qué apps se ven y cómo se abren; no las abre.

| Grupo | Contenido |
|---|---|
| Launchpad | estilo (`FupSegmented`: Cuadrícula, Lista), tamaño de iconos (slider), mostrar nombres, orden, cerrar al abrir una app, recordar posición (claves `launchpad*` de 7.6) y «Quitar todas las fijadas» |
| Lanzadores | «Lanzador del Launchpad» (Agregar o Quitar, Anclar al Dock o Mostrar lanzador; 7.4 y 8.4), «Agregar todos los lanzadores», «Quitar todos los lanzadores» |
| Lista de apps | `FupSearchField` y filas de 44: icono de 28, nombre, interruptor «Fijada», interruptor «Lanzador», tamaño de ventana (`1280 x 800`, `secondaryLabel`, vacío = hereda; clic abre el editor 10.2) |

**Notificaciones y llamadas.** «Mostrar notificaciones de este teléfono», «Mostrar llamadas», «Escuchar llamadas
(activado por defecto)», «Permisos de llamadas...» (abre `CallPermissionDialog`), estado del permiso de acceso a
notificaciones del teléfono (`FupStatusRow`) y, solo en macOS, el grupo «Notificaciones del sistema» con estado del
permiso. El estilo nativo del sistema es el valor predeterminado en macOS; el usuario puede escoger el estilo popup
globalmente.

**Pantalla y audio.** Reúne en un tab las opciones de tamaño/resolución, codec, modo de transmisión y audio de
scrcpy.

**Dispositivo.** Contiene nombre, modelo, conexión, id, emparejar/desemparejar, reconectar, ajustes avanzados y
olvidar dispositivo.



### 1.5 Qué sustituye esto

| Documento y sección | Cambio |
|---|---|
| `design_system_fup.md` 6.1 (ventana principal con barra lateral de dispositivos) | Adaptada: lista de dispositivos fija a la izquierda; el contenido de 6.1 (cabecera, rejilla, `AppTile`, estados vacíos) queda directamente en el panel principal al seleccionar un dispositivo |
| `design_system_fup.md` 6.3 (rejilla de tarjetas e inspector lateral) | Sustituida por 1.2 y 2 de este documento. La configuración e identidad se abren desde el diálogo del dispositivo |
| `design_system_fup.md` 10.2 (página de ajustes por dispositivo con barra lateral de secciones) | El contenido se conserva; la navegación pasa a las cuatro pestañas del diálogo de configuración descrito en 1.4 |
| `design_system_fup.md` 11 (botón Inicio en la cabecera) | No hay pestaña ni botón Inicio en el panel principal; Launchpad sigue siendo una acción separada del dispositivo |
| `design_desktop_ui.md` 8.1 y 8.2 (maestro-detalle, entradas del Centro de control) | Sustituidas. Las entradas pasan a ser: abrir FUP, bandeja «Abrir FUP», Ctrl/Cmd+Mayús+D |
| `design_desktop_ui.md` 7.5.1 y 7.5.2 (Cuadrícula grande, Menú compacto) | Sustituidas por el Launchpad de 4. Se conserva el modelo común (`HomeModel`, `HomeProxy`) y la lista (7.5.3) |

## 2. Tarjeta de dispositivo

### 2.1 Datos que necesita

La tarjeta es pura presentación: la integración le entrega una instantánea y nada más (como ya hace
`DeviceInfoSnapshot`). Campos nuevos respecto a la instantánea actual:

| Campo | Origen | Notas |
|---|---|---|
| `title` | prioridad: nombre elegido por el usuario > nombre leído del dispositivo > modelo comercial > modelo > id | «nombre leído» = `adb shell settings get global device_name` (ajuste «Nombre del dispositivo»); si devuelve vacío, `null` o el propio id, se descarta. Se guarda como `modelHint`/nombre leído en el registro (`DeviceProfiles`) para mostrarlo sin conexión |
| `subtitle` | el id: serie adb (USB) o `ip:puerto` (TCP) | una línea, `callout`, elipsis en el medio (`Qt::ElideMiddle`); texto plano. Con TCP se muestra la dirección, que es el id real |
| `manufacturer`, `brand`, `model`, `marketName` | `ro.product.manufacturer`, `ro.product.brand`, `ro.product.model`, `ro.product.marketname` | una sola llamada `getprop` al conectar; se guardan; los valores se normalizan a minúsculas sin espacios para comparar y se muestran como texto plano |
| `brandId` | resultado de 2.3 | cadena estable (`samsung`, `google`...) o vacío |
| `wallpaper` | 2.2 | `QImage` ya reducida o nula |
| `battery`, `charging` | lo que ya expone el teléfono | opcional; si falta, el chip no se dibuja |
| `connection`, `paired`, `pairingPending`, `legacyApp`, `companionInstalled`, `unauthorized` | los de la instantánea actual más `unauthorized` | de aquí sale el estado (2.6) |

### 2.2 Fondo de la tarjeta

Prioridad: (1) imagen elegida por el usuario en la pestaña Dispositivo, (2) fondo de pantalla del dispositivo
si el interruptor está activo y hay imagen, (3) degradado de la marca (2.5). El fondo se dibuja siempre con
recorte «cubrir» (`Qt::KeepAspectRatioByExpanding`) centrado en x y con el punto focal al 42 % de la altura (los
fondos verticales suelen tener el interés algo por encima del centro). Se pinta con `QPainterPath::addRoundedRect`
como máscara; nunca estirada ni recortada a la fuerza.

Obtención del fondo de pantalla (implementada):

- La app Android lo obtiene con `WallpaperManager`, lo reduce a 800 px de lado mayor, JPEG calidad 80, y lo envía
  a `POST /wallpaper` como base64 (tope de 1 MB). El escritorio valida la imagen y la guarda en la caché privada
  del dispositivo (`<CacheLocation>/org.santech.fup/<id>/wallpaper.jpg`).
- La sincronización se encola al completar el hello y se omite si el hash en memoria no cambió; no se sube a otro
  servicio. «Olvidar dispositivo» borra el archivo guardado.
- Android declara `READ_EXTERNAL_STORAGE` y `READ_MEDIA_IMAGES`; el escritorio solicita los permisos que puede
  conceder por ADB. El acceso varía por versión/dispositivo y debe verificarse en teléfonos reales.
- El icono de dispositivo usa el wallpaper cacheado con el logo de marca; el icono personalizado del usuario tiene
  prioridad. Se reutiliza en la tarjeta, cabecera del dispositivo y Launchpad. Si todavía no hay imagen, se usa el
  icono de perfil disponible.

### 2.3 Marca por modelo

`BrandCatalog::identify(manufacturer, brand, model, marketName)` devuelve `brandId`. Reglas, por orden: (1)
`manufacturer` normalizado contra la tabla; (2) `brand` normalizado (cubre submarcas: Redmi, POCO); (3)
prefijo del `model` (`sm-` Samsung, `pixel` Google, `cph` Oppo/OnePlus según manufacturer, `rmx` Realme); (4)
vacío (marca desconocida). Nunca se deduce de un nombre que el usuario haya escrito.

| `brandId` | Coincide con (normalizado) | Color base del degradado (aproximado) |
|---|---|---|
| `samsung` | manufacturer `samsung`; modelo `sm-*` | #1428A0 |
| `google` | manufacturer `google`; modelo `pixel*` | #4285F4 |
| `xiaomi` | manufacturer `xiaomi`; brand `xiaomi` o `redmi` | #FF6900 |
| `poco` | brand `poco` | #FFC400 |
| `oneplus` | manufacturer `oneplus` | #EB0028 |
| `motorola` | manufacturer `motorola` | #2A5BD7 |
| `sony` | manufacturer `sony` | #2B2B30 (grafito) |
| `huawei` | manufacturer `huawei` | #CF0A2C |
| `honor` | manufacturer o brand `honor` | #0F6CF5 |
| `oppo` | manufacturer `oppo` | #1D8F5A |
| `realme` | manufacturer `realme` | #FFC915 |
| `vivo` | manufacturer `vivo` | #415FFF |
| `nothing` | manufacturer `nothing` | #D71921 sobre grafito |
| `asus` | manufacturer `asus` | #00539B |
| `nokia` | manufacturer `hmd global` o `nokia` | #124191 |
| `transsion` | manufacturer `tecno`, `infinix`, `itel` | #1A6BFF |
| (otros) | cualquier otro | neutro (2.5) |

Los colores son aproximados y sirven de punto de partida: image-designer o valeria los contrastan con la
identidad real de cada marca antes de fijarlos; esta tabla no los hace normativos. Los dispositivos con
`manufacturer` que no está en la tabla se muestran con el nombre del fabricante (texto plano, recortado a 16
caracteres) en el chip de marca y el glifo `phone`.

Logo: marca simplificada, monocroma y de plantilla (blanca sobre la tarjeta), un SVG por marca en
`app/ui/brands/<brandId>.svg`, dibujado con el mismo motor que los iconos (4.7: `FupIcon`, `CompositionMode_SourceIn`).
Si el SVG de una marca no existe, se usa el glifo `phone` y el nombre en texto (el catálogo funciona sin los
logos). Origen y derechos de los logos: decisión abierta 6.

### 2.4 Anatomía y medidas (tarjeta 293 x 183; todo en proporción cuando `w` cambia)

Radio 18 (excepción documentada: el resto del sistema usa 14; con imagen a todo el fondo, 14 se ve apretado).
Borde de 1 px: `separator` en claro; en oscuro, blanco al 10 % más el filo superior blanco al 8 % (1.4). Sombra e1
en reposo. Relleno interior 16 (12 arriba).

```
 y=12   +--------------------------------------------------+
        | (logo 28)                          (▮ 82 %) 22   |   fila superior
        |                                                  |
        |         imagen de fondo (scrim empieza en 0,28 h)|
 y=93   | Pixel de Ana                       <- title 20/24|
 y=121  | 29101FDH2000XX                     <- callout 12/16 (id)
 y=137  | (⎍ USB) (✓ Emparejado)             [ Configurar ] |   fila de estado 22 y acción 28
        +--------------------------------------------------+   y=167 (16 de margen inferior)
```

| Elemento | Medida y estilo |
|---|---|
| Chip de marca | alto 28, radio 14 (píldora), mínimo 28 de ancho, relleno negro al 60 %, logo blanco de 16 de alto (máx. 56 de ancho) o glifo `phone` de 16; sin logo: nombre del fabricante en `caption` blanco. Sin hover propio |
| Chip de batería | alto 22, píldora, negro al 60 %, icono `battery` (o `battery-charging`) de 14 y texto `caption` blanco «82 %» (cifras en celdas fijas). Solo conectado y con dato. Por debajo de 20 %: texto «15 % · baja» y el icono en `warning`; el texto también lo dice |
| Título | `title` (20 pt, DemiBold, tracking -0,20), blanco, una línea con elipsis a la derecha, tooltip con el nombre completo; sombra de texto 0 / 1 / 2 px negro al 35 % |
| Subtítulo | el id, `callout` (12 pt), blanco al 85 %, elipsis en el medio, misma sombra; sin selección |
| Chips de estado | alto 22, píldora, negro al 60 %, glifo de 12 + texto `caption` (Medium, +0,07) blanco; el color solo va en el glifo (`success`, `warning`, `danger`, blanco). Separación 6. Si no caben, el chip de emparejamiento pasa a solo glifo con tooltip; el de conexión nunca |
| Acción | píldora de 28, relleno blanco, texto negro headline (`caption` de 12 pt en tarjetas de 264 de ancho), solo en los estados que lo piden (2.6); es un control propio con foco y `accessibleName` |
| Escalado | todos los textos y chips siguen la fuente del sistema; las alturas fijas se pasan a `minimumHeight` para respetar texto grande; con fuente grande el chip de batería se oculta antes que el de conexión |

Contraste (AA) y velo, calculado para el peor caso, un fondo de pantalla blanco puro (255):

- Scrim vertical en el fondo de la tarjeta (negro): alfa 0 en el 28 % de la altura, 0,60 en el 50 %, 0,72 en el
  100 %. La parte superior del título arranca hacia el 51 % de la altura (alfa efectivo 0,60).
- Con alfa 0,60 sobre blanco el fondo compuesto es 102 (luminancia relativa 0,133). Texto blanco: 1,05 / 0,183 =
  5,7:1 (mínimo AA 4,5:1 para el subtítulo de 12 pt y los chips). El título de 20 pt DemiBold (texto grande,
  3:1) tiene mucho margen. El subtítulo al 85 % compone 224 sobre 102, también por encima de 4,5:1.
- Los chips llevan fondo propio (negro al 60 %), así que sobre fondo blanco compuesto 102 cumplen igual (5,7:1);
  el chip de la fila superior está fuera del scrim y por eso no puede depender de él.
- Película de 8 % de negro sobre toda la imagen en claro y de 14 % en oscuro: quita el brillo y evita que un
  fondo muy claro quede como un agujero en la rejilla.
- Alto contraste de macOS («Aumentar contraste») o de Windows: scrim 0,80, chips opacos (negro 100 %) y borde de 2 px. Sin
  imagen en el modo de alto contraste de Windows: relleno `secondaryBackground`, texto `label`, borde de 2 px.
- Gráficos (glifos de estado): 3:1 mínimo; `success` (#30D158) sobre el chip compuesto (102) da 3,0:1, en el límite.
  Si valeria mide menos de 3:1 con otro tema, el glifo pasa a blanco y el estado queda en el texto del chip.

### 2.5 Degradado de la marca (recurso cuando no hay imagen)

Excepción explícita a la regla de «sin degradados decorativos» del sistema: aquí el degradado no es
decoración, es identificación (la marca) y relleno de una imagen que falta. Solo existe en la tarjeta y en el
tinte de la cabecera de la vista (5.7).

- Base: color de 2.3. Lineal a 135° (de arriba a la izquierda a abajo a la derecha): inicio `mix(base, negro, 0,15)`,
  fin `mix(base, negro, 0,55)`. En oscuro se oscurece un 10 % más. Brillo suave: degradado radial con centro en el
  25 % x, 20 % y, radio 70 % del lado mayor, blanco al 10 % hacia transparente.
- Marca desconocida: grafito `#3A3A3F` a `#1C1C1F` mezclado un 25 % con `accent`, mismo brillo radial.
- Colores muy claros (`realme`, `poco`): la base se mezcla un 25 % con negro antes de aplicar lo anterior; así el
  texto blanco y el scrim mantienen el contraste sin depender del peor caso de 2.4.
- Un solo degradado por tarjeta; ningún movimiento propio.

### 2.6 Estados

| Estado | Cuándo | Aspecto | Chips (fila de estado) | Acción en la tarjeta |
|---|---|---|---|---|
| Conectado por USB | adb `device` por USB, app y emparejamiento correctos | imagen o degradado a color, scrim base | `usb-cable` «USB», `check` «Emparejado» | ninguna |
| Conectado por Wi-Fi | adb por TCP | igual | `wifi` «Wi-Fi», `check` «Emparejado» | ninguna |
| Sin app FUP | conectado y `companionInstalled` falso | igual, chip de aviso | transporte, `alert` (`warning`) «Sin app FUP» | «Configurar» (abre el asistente en la página App y permisos) |
| No emparejado o app antigua | conectado, no emparejado (`legacyApp` o sin token) | igual | transporte, `alert` (`warning`) «No emparejado» o «App antigua» | «Emparejar» (misma acción que la franja de estado) |
| Emparejando | `pairingPending` | igual | transporte, `FupProgressRing` de 12 indeterminado + «Emparejando...» | ninguna |
| Sin autorizar | adb `unauthorized` | imagen en escala de grises al 60 %, scrim 0,66 | `alert` «Autoriza en el teléfono» | ninguna (el texto es la instrucción) |
| Desconectado | adb `offline` o no listado, dispositivo conocido | imagen en escala de grises completa, brillo -10 %, scrim 0,68; título blanco al 90 %; sin batería | `cloud-off` «Sin conexión» y, en una segunda línea de `caption` blanco al 70 %, «Visto el 12 dic 2026» (formato de 8.2) | «Reconectar» (secundaria translúcida: relleno blanco al 20 %, texto blanco) |

Reglas:

- Cada estado lleva glifo y texto; el color nunca es la única señal. La escala de grises del desconectado es un
  refuerzo, no la señal.
- `accessibleName` de la tarjeta: frase completa («Pixel de Ana, Pixel 7, USB, emparejado, batería 82 por ciento,
  conectado ahora»). `accessibleDescription`: «Pulsa para abrir. Menú contextual con más opciones.»
- La acción de la tarjeta es un segundo punto de foco (Tab desde la tarjeta); Intro sobre la tarjeta abre el
  dispositivo, Intro sobre la acción la ejecuta. Pulsar la acción no abre la vista.
- Un cambio de estado hace fundido cruzado de 150 ms de la fila de estado y, si cambia la acción, la acción
  entra con `micro` (escala 0,9 a 1). Al pasar a conectado, la tarjeta hace el pulso de 3.7 (escala 1,0 a
  1,02 a 1,0 con `micro`, háptica en macOS solo si el dedo está en el trackpad; en Windows y Linux el anillo que se
  expande de 3.7). Una vez por evento.

### 2.7 Interacción de la tarjeta

| Evento | Respuesta |
|---|---|
| Hover | escala 1,015 y sombra de e1 a e2 con `default`; la imagen hace zoom de 1,00 a 1,04 y se desplaza hasta ±6 px siguiendo el puntero (paralaje, `default`; en movimiento reducido, sin paralaje ni zoom) |
| Pulsación | escala 0,97 en el mismo fotograma (3.4) y vuelve con `press` al soltar; con teclado (Espacio o Intro), igual |
| Foco de teclado | anillo de 3 px `accent` al 50 % a 1 px del borde, radio 18 + 4 |
| Clic | abre la vista del dispositivo (1.3) |
| Clic derecho | menú de 1.2 |
| Arrastre | no reordena (decisión abierta 7) |
| Cursor | flecha normal (no mano): es un botón de escritorio, no un enlace |

## 3. Ciclo de vida de la ventana, el Dock y la bandeja

Principio: FUP es un servicio que vive en el área de notificación; el Centro de control es una ventana que el
usuario abre cuando quiere. Abrir una app de teléfono nunca obliga a ver el Centro de control.

### 3.1 Estados de la aplicación

| Estado | Ventanas visibles | Icono en el Dock / barra de tareas | Área de notificación |
|---|---|---|---|
| En segundo plano | ninguna del Centro de control (puede haber ventanas de apps del teléfono, Launchpad, popups) | macOS: no hay icono de FUP. Windows: ninguno de FUP. Linux: ninguno | sí, siempre |
| Centro de control visible | el Centro de control | sí | sí |
| Centro de control minimizado | ninguna a la vista; está en el Dock / barra de tareas | sí (con la miniatura en macOS) | sí |

Las ventanas de apps del teléfono son procesos scrcpy propios: tienen su propio botón en el Dock o la barra de
tareas y no cuentan para este estado. El Launchpad y los popups son paneles de FUP que no cambian el estado.

### 3.2 Reglas

1. Cerrar el Centro de control (semáforo rojo, X de la barra de título, Cmd/Ctrl+W, Esc en la lista) lo oculta y deja
   a FUP en segundo plano: el icono desaparece del Dock (macOS) o de la barra de tareas (Windows, Linux). No sale de
   la aplicación.
2. Minimizar (semáforo amarillo, Cmd+M, botón de minimizar) no cambia nada: el icono se queda en el Dock o la barra
   de tareas y el estado es «minimizado». Recuperarlo desde el Dock o la barra restaura la ventana.
3. Salir es una acción explícita: «Salir de FUP» en el menú del área de notificación, Cmd/Ctrl+Q o el menú de la
   aplicación; mantiene la hoja de confirmación (`FupSheet`) si hay ventanas de teléfono o una llamada.
4. Abrir una app del teléfono desde el Launchpad, desde un lanzador nativo (`fup://launch`), desde el menú de la
   bandeja o desde una app: no muestra el Centro de control, no cambia de espacio ni de escritorio y no activa a
   FUP si ya hay una app activa. Solo aparece la ventana de scrcpy de la app.
5. Si FUP no estaba abierto, un lanzador lo arranca directamente en segundo plano (sin ventana, sin onboarding)
   y abre la app. Un error en ese camino (faltan herramientas, teléfono sin conexión) no abre ventanas: sale
   como notificación (nativa en macOS, mensaje de bandeja en Windows y Linux) con la acción «Abrir FUP».
6. El Centro de control solo se muestra por una acción explícita (tabla 3.3).
7. La primera vez que se oculta el Centro de control se muestra una sola vez un `FupToast` / notificación («FUP sigue
   en la barra de menús...» / «...en la bandeja»; clave `ui/closeHintShown`).

### 3.3 Qué abre qué

| Disparador | Resultado |
|---|---|
| Doble clic en FUP.app, Spotlight, menú Inicio, acceso del escritorio, segunda instancia (`show`) | Centro de control (Lista) |
| Arranque cold start con apertura explícita | tras un margen de gracia de 350 ms sin recibir `fup://` ni `--background`, el Centro de control; durante el margen no se muestra nada |
| Inicio de sesión (`QAutostart`, con el argumento `--background`) | segundo plano, sin ventana |
| `fup://launch?device=&pkg=` (lanzador nativo, enlace) | segundo plano; solo la app |
| `fup://home?device=` (lanzador del Launchpad) | Launchpad del dispositivo anclado al área de notificación; sin Centro de control |
| Clic en el icono del área de notificación | Launchpad (4.1); clic derecho o Ctrl+clic: menú |
| Menú del área de notificación «Abrir FUP» | Centro de control (Lista) |
| Ctrl/Cmd+Mayús+D | Centro de control |
| Clic en el icono del Dock cuando la ventana está oculta o minimizada | restaura el Centro de control (el icono del Dock solo existe en estado visible o minimizado) |
| Primera vez en la vida (onboarding no hecho) con arranque explícito | `OnboardingWindow`; al terminar, el Centro de control |
| Primera vez, arranque desde un lanzador | segundo plano; aviso con «Abrir FUP» |

### 3.4 macOS

Mecanismo: política de activación de `NSApplication`, no `Qt::Tool`.

- `Info.plist`: `LSUIElement = true` (el proceso arranca como «agente»: sin icono en el Dock ni barra de menús
  propia, sin rebote al abrir). Añadir al `info_mac.plist` (decisión abierta 8: la alternativa es `LSUIElement`
  falso y bajar la política al arrancar, que deja un parpadeo del icono del Dock al abrir un lanzador).
- Al mostrar el Centro de control: `mac_effects::setDockVisible(true)` → `NSApp.setActivationPolicy(.regular)`, en
  el mismo ciclo del bucle de eventos, después `activateIgnoringOtherApps` (si no, la ventana puede quedar tras
  otras apps y el menú de la aplicación tarda en aparecer). Entonces aparecen el icono del Dock y la barra de
  menús (Archivo, Dispositivos, Ayuda).
- Al ocultarlo (`closeEvent`: ignora el cierre, `hide()`, y `setDockVisible(false)` → `.accessory`). Si hay ventanas del
  Centro de control minimizadas, no se baja la política. Se comprueba `isMinimized()` y `isVisible()` de todas
  las ventanas del Centro de control (solo hay una instancia).
- Minimizar mantiene `.regular`: se escucha `QWindowStateChange` y no se hace nada.
- El Dock restaura con `applicationShouldHandleReopen`: el `Application::clickedOnDock` existente (se usa hoy
  en `main.cpp`) debe mostrar el Centro de control solo si hay `.regular`; en `.accessory` no hay icono que
  pulsar.
- Menú de la aplicación y barra de menús: solo existen mientras el estado es `.regular`. Los atajos globales
  (Cmd+Mayús+D) siguen disponibles a través de un `QShortcut` de aplicación.
- `QSystemTrayIcon` en macOS es un `NSStatusItem`; no depende de la política (sigue visible en `.accessory`).
- Native launchers (los `.app` de `~/Applications/FUP`): deben llevar `LSUIElement` o `LSBackgroundOnly` para que
  el propio lanzador no abra un segundo icono en el Dock mientras llama a FUP. Verificar el estado actual del
  escritor (`native_launcher_writer_mac.cpp`).
- Sin verificar: que subir y bajar la política repetidas veces no deje al Dock con el icono equivocado o la barra de
  menús sin repintar en macOS reciente; que una ventana Qt creada en `.accessory` y mostrada tras pasar a `.regular`
  reciba el foco de teclado sin un clic extra. Si falla, la ventana se oculta y se vuelve a crear.

### 3.5 Windows

- El Centro de control es una ventana normal con botón en la barra de tareas; ocultarla (`hide()`) quita el botón.
  Minimizar la deja en la barra. `setQuitOnLastWindowClosed(false)` ya está.
- Lanzadores (`.lnk` de 7.4): no abren ventana; solo scrcpy.
- Windows 11 oculta los iconos nuevos en el desbordamiento del área de notificación. La primera vez (clave
  `ui/closeHintShown` y detección de que el icono no es visible no es posible desde Qt) el aviso de 3.2.7 dice cómo
  fijarlo («Arrastra el icono de FUP fuera de las flechas de la bandeja»). No hay API para fijarlo.
- Popups auxiliares: ventanas `Qt::Tool`; Launchpad: `Qt::Popup | Qt::FramelessWindowHint`, sin botón de cerrar y con descarte nativo al perder foco.

### 3.6 Linux

- `QSystemTrayIcon::isSystemTrayAvailable()` decide: con bandeja, igual que Windows. Sin bandeja (GNOME sin la
  extensión AppIndicator, algunos Wayland): cerrar el Centro de control no puede ocultarlo del todo porque el
  usuario perdería el acceso. En ese caso el botón de cerrar minimiza (la ventana queda en el panel de tareas) y el
  Centro de control muestra un `FupBanner` permanente: «FUP no encuentra un área de notificación. Instala la extensión
  AppIndicator o deja esta ventana minimizada.» Los avisos de 3.2.5 salen como notificación de escritorio.
- Los lanzadores `.desktop` y el manejador `x-scheme-handler/fup` no abren ventana (3.3).
- Wayland: la posición del Launchpad (4.1) no se puede fijar con precisión; sin verificar.

### 3.7 Resumen de atajos de ventana

| Atajo | Acción |
|---|---|
| Cmd/Ctrl+W | ocultar el Centro de control (segundo plano) |
| Cmd+M (macOS) | minimizar |
| Cmd/Ctrl+Q | salir (con confirmación si aplica) |
| Cmd/Ctrl+, | Ajustes globales |
| Cmd/Ctrl+N | Agregar dispositivo (asistente en Teléfono) |
| Esc | limpiar la búsqueda activa o, si está vacía, ocultar el Centro de control al área de notificación |
| Cmd/Ctrl+F | enfocar búsqueda de aplicaciones |
| Cmd/Ctrl+Mayús+D | mostrar el Centro de control |

## 4. Launchpad tipo menú

Sustituye a Cuadrícula grande y Menú compacto (7.5.1 y 7.5.2 de `design_desktop_ui.md`) por un popup anclado, ligero,
como los extras de la barra de menús. Hereda el modelo común (7.2: `HomeModel`, `HomeProxy`, `AppDelegate`,
menú contextual 3.1 y 3.2, estados 7.3). La lista (7.5.3) pasa a ser el segundo contenido del mismo popup.

### 4.1 Anclaje y apertura

| Origen | Posición |
|---|---|
| Clic en el icono del área de notificación (macOS) | bajo el icono: borde superior a 6 px por debajo de la barra de menús, centrado en el centro del icono, con 8 px mínimos a los bordes de la pantalla (`QSystemTrayIcon::geometry()`) |
| Windows | encima del icono, a 12 px del borde de la barra de tareas, alineado a la derecha del icono con 8 px mínimos al borde; si la barra está en otro borde, el popup se abre hacia el interior (se deduce comparando `screen->geometry()` y `availableGeometry()`) |
| Linux con bandeja | junto al icono si `geometry()` es válido; si no, esquina superior derecha de la pantalla del puntero (8 px de margen) |
| `fup://home` y atajos | en el puntero (centrado horizontalmente, 12 px por debajo), recortado a la pantalla |
| Wayland | sin posición absoluta posible: se abre donde decida el compositor; sin verificar |

Sin flecha ni «pico» (los extras de la barra de menús actuales no la llevan). Varias pantallas: la pantalla del
icono (o del puntero si no hay geometría).

### 4.2 Forma y material

| Elemento | Valor |
|---|---|
| Ventana | `Qt::Popup | Qt::FramelessWindowHint`, `WA_TranslucentBackground`; sin botón de cerrar, Dock ni barra de tareas; Qt oculta el popup al hacer clic fuera |
| Radio | 14 |
| Borde | 1 px `separator` (claro); en oscuro, blanco al 10 % más filo superior |
| Material | `QPalette::Window` con alfa 0,84 en la superficie del popup; el exterior permanece transparente y conserva la sombra |
| Sombra | macOS: la del sistema (`hasShadow = YES`); Windows y Linux: dibujada e2 (`0 / 8 / 24 / 0,18`; en oscuro más 0,12) |
| Fondo si transparencia reducida | `secondaryBackground` opaco |
| Sin cabecera con botón de cerrar | no hay X ni botón alguno de cerrar; se cierra solo con las acciones de 4.4 |

### 4.3 Contenido

```
+------------------------------------------+
|  [⌕ Buscar aplicaciones               (x)]|   búsqueda 28, margen 12
|                                          |
|  Fijadas                                 |   FupSectionHeader (solo si hay)
|  [ico][ico][ico][ico][ico]               |
|  Todas las apps                          |
|  [ico][ico][ico][ico][ico]               |   cuadrícula 5 columnas
|  [ico][ico][ico][ico][ico]               |
|------------------------------------------|
|  [Pixel de Ana ⌄]           [▦|☰]  [⚙]   |   pie 44
+------------------------------------------+
```

Cuadrícula (contenido por defecto en todos los sistemas, `launchpadStyle` = `grid`; deja de haber un valor
distinto por sistema):

| Elemento | Medida |
|---|---|
| Ancho | 420 |
| Alto | mínimo 300, máximo 560 (o 80 % del alto útil de la pantalla); se ajusta al contenido hasta el máximo, el resto se desplaza |
| Margen | 12 laterales, búsqueda a 12 del borde superior, 12 entre búsqueda y contenido |
| Celda | 76 x 88; icono de 48 (radio 22 %) centrado a 8 del borde superior; etiqueta `callout` (12 pt) una línea con elipsis, ancho 72, a 6 bajo el icono |
| Columnas | 5 (5 x 76 = 380 + márgenes 12 x 2 = 404; 8 sobran y se reparten como separación de 4) |
| Estados de celda | reposo; hover relleno `fill` radio 12; pulsado `fillPressed` y escala 0,97 con `press`; foco anillo de 3 px; seleccionada con teclado igual que hover más anillo |
| Encabezados | `FupSectionHeader` («Fijadas», «Todas las apps»), solo «Todas las apps» si no hay fijadas |
| Desplazamiento | vertical fino, borde de desplazamiento de 16 bajo la búsqueda (2.4 del sistema); barra superpuesta |
| Pie | 44 de alto, línea fina superior, 12 de margen; izquierda: botón del dispositivo (icono del dispositivo de 20 + nombre `callout` + `chevron-down` si hay más de uno; con uno, sin chevron ni acción); derecha: `FupSegmented` de dos segmentos de icono (`grid`, `list`, 28 de alto) y botón terciario `sliders` («Ajustes del Launchpad...», abre la vista del dispositivo en Aplicaciones y oculta el popup) |

Lista (`launchpadStyle` = `list`): ancho 320; filas de 36 con icono de 28 y texto `body`; letras fijas
(7.5.3); alto máximo 520; el mismo pie.

Cambio de dispositivo (botón del pie): menú nativo con los dispositivos conectados y, atenuados, los
conocidos; elegir uno recarga el contenido con fundido cruzado de 150 ms. El dispositivo elegido por defecto es el
último usado o el único conectado.

Estados (7.3): cargando, sin apps, sin resultados, sin conexión (recuadro «%1 está sin conexión» con «Reconectar» y
la rejilla atenuada), herramientas faltantes y dispositivo desconocido. Se muestran dentro del popup con la misma
altura mínima de 300.

### 4.4 Cierre y teclado

Se oculta, sin botón, en cualquiera de estos casos (todos juntos, por ser la forma de comportarse de un menú):

1. Clic fuera: filtro de eventos de aplicación que ve `MouseButtonPress` con la posición global fuera de la
   geometría del popup (y de sus hijos: menús contextuales, hoja), más `WindowDeactivate`; en macOS además
   `applicationStateChanged(ApplicationInactive)` (clic en otra aplicación).
2. Esc: si la búsqueda tiene texto, lo borra; si está vacía, cierra.
3. Abrir una app: cierra tras el efecto de lanzamiento (4.5), salvo `launchpadCloseOnOpen` desactivado (7.6).
4. Pulsar de nuevo el icono del área de notificación: cierra. Antiparpadeo: si el popup se cerró por pérdida de foco
   hace menos de 250 ms, el clic en el icono no lo reabre (es el mismo clic que lo cerró).
5. Cambio de espacio, bloqueo de pantalla o la pantalla del popup deja de existir.
6. Un diálogo o hoja propios abiertos desde el popup (por ejemplo «Agregar todos los lanzadores») mantienen el
   popup abierto mientras duren; al terminar el foco vuelve a él.

Teclado: al abrir, el foco está en la búsqueda; escribir en cualquier celda pasa a la búsqueda; flechas mueven
por la cuadrícula; Intro abre la app enfocada; Mayús+Intro la abre como pantalla del teléfono; Menú / Mayús+F10, menú
contextual; Tab recorre búsqueda, rejilla, pie; Cmd/Ctrl+, abre «Ajustes del Launchpad...»; Cmd/Ctrl+W cierra.

### 4.5 Animación

Resortes de 3.2 (se mantienen) y principio de 3.1: entrada y salida por el mismo camino, origen en el anclaje.

| Fase | Movimiento |
|---|---|
| Entrada | escala 0,96 a 1 y opacidad 0 a 1 con origen en el punto de anclaje, más desplazamiento de 8 px desde el borde anclado hacia dentro; resorte `sheet` (~280 ms) |
| Contenido | las primeras 12 celdas visibles entran con opacidad 0 a 1 y escala 0,92 a 1, retardo de 12 ms por celda (máximo 120 ms en total); solo la primera vez que se abre en una sesión y siempre sin contenido de estado vacío |
| Salida | escala 1 a 0,97, opacidad 1 a 0, mismo origen, resorte `damping 1,0 response 0,22` (~160 ms); se puede interrumpir con un nuevo clic en el icono sin saltos |
| Lanzar una app | la celda pulsada hace un pulso de escala 1,0 a 1,10 con `micro` en 120 ms; la ventana de la app se lanza en el acto, el popup empieza a salir a los 90 ms (el pulso se ve, el lanzamiento no espera) |
| Cambio de dispositivo o de contenido | fundido cruzado de 150 ms y desplazamiento horizontal de 24 px en el sentido de la lista |
| Movimiento reducido | entrada y salida solo fundido de 120 ms, sin escala, sin pulso, sin retardos de celdas |

## 5. «Más vida»: movimiento, materiales y detalles

Objetivo: que el Centro de control se sienta vivo sin ruido. Cada elemento tiene propósito (orientar, confirmar
o dar continuidad) y una vía de desactivación (movimiento reducido, transparencia reducida). Todo se implementa con
`SpringAnimation` y `QPainter` en Qt 5.15; lo que necesita código nativo se marca **[.mm]** (solo macOS, en
`ui/mac_effects.mm` o archivo propio) o **[win]** (llamada a la API de Windows desde C++, sin Objective-C).

### 5.1 Movimiento con propósito (inventario)

| Dónde | Efecto | Propósito | Resorte | Reducido |
|---|---|---|---|---|
| Apertura del Centro de control | ventana: escala 0,98 a 1 y opacidad 0 a 1; las tarjetas entran con 12 px de subida y retardo de 30 ms entre ellas (máximo 6, 180 ms) | orientar, dar entrada | `sheet` | solo fundido de 150 ms |
| Lista a vista | empuje horizontal de 80 px | mantener el modelo mental («entré en un dispositivo») | `default` | fundido cruzado |
| Pestañas | píldora viaja; contenido cruza con 24 px | mostrar que son vecinas | `default` | fundido |
| Tarjeta | hover (escala, paralaje, sombra), pulsación 0,97, reorden | respuesta y jerarquía | `default`, `press` | sin escala ni paralaje |
| Cambio de estado de un dispositivo | fundido cruzado de la fila de estado, acción entra con escala | confirmar un cambio real | `micro` | fundido |
| Dispositivo conectado | pulso 1,0 a 1,02 a 1,0 (más anillo en Windows y Linux, háptica en macOS) | confirmar un evento importante, una vez | `micro` | sin pulso |
| Fondo de pantalla llega | fundido cruzado de 250 ms de degradado a imagen | continuidad | lineal | 150 ms |
| Launchpad | 4.5 | origen y salida coherentes | `sheet` | fundido |
| Notificación nativa | la gestiona el sistema | | | |

Prohibido: bucles continuos, fondos que se muevan solos, parpadeos de aviso, rebotes mayores de lo definido en
`sheet`/`micro`. Los únicos movimientos en bucle son el anillo de «Emparejando...» (con su alternativa
reducida) y el indicador de «Reconectando».

### 5.2 Vibrancy y materiales

| Superficie | macOS **[.mm]** | Windows | Linux |
|---|---|---|---|
| Fila H y fila T del Centro de control | transparentes sobre el contenido, con el borde de desplazamiento de 16; opcionalmente `NSVisualEffectMaterialHeaderView` si valeria comprueba que no choca con `WA_TranslucentBackground` de la ventana (P2) | `background` sólido | `background` sólido |
| Fondo del Centro de control | `NSVisualEffectMaterialUnderWindowBackground` bajo la lista (P2); si no, `groupedBackground` sólido | Mica **[win]** (`DwmSetWindowAttribute(DWMWA_SYSTEMBACKDROP_TYPE)`, Windows 11 22H2 o superior), con `groupedBackground` si no está; P3 | sólido |
| Launchpad | `NSVisualEffectMaterialMenu` (4.2) | `secondaryBackground` + e2 (Acrylic opcional, P3) | sólido |
| Chips sobre imagen | traslúcido real no necesario: relleno negro al 60 % | igual | igual |
| Hoja de confirmación | `Sheet` (ya en el sistema de diseño) | sólido | sólido |

Transparencia reducida (macOS «Reducir transparencia», Windows «Efectos de transparencia» desactivados): todo
sólido con línea fina; se reevalúa en caliente (2.3 del sistema). Alto contraste: sin material y sin imagen (2.4).

### 5.3 Microinteracciones

- Botones y filas: pulsación 0,97 en el mismo fotograma, hover con relleno que sube sin retardo (3.4).
- Cifras de batería y contadores: cambio de dígito con fundido cruzado de 120 ms en celdas fijas (sin salto de ancho).
- Chip de batería baja: el icono pasa a `warning` con un único pulso `micro`, una vez, al cruzar el 20 %.
- Copiar el id (clic derecho en el subtítulo de la vista, «Copiar identificador»): el texto cambia un instante a
  «Copiado» (1,5 s) con fundido cruzado; sin toast.
- Interruptores, segmentados y deslizadores: los del kit (4.2), sin nada nuevo.
- Estado vacío del Centro de control: la ilustración del onboarding, con el pulso una sola vez.
- Brillo de hover en la tarjeta: degradado radial blanco al 8 % (radio 60 % del ancho) centrado en el puntero,
  desplazado con el mismo resorte que el paralaje; sin reducido.

### 5.4 Iconografía

Reglas de 4.7 del sistema (plantilla, trazo de 1,75 px, 24 px, a 16 y 20 en uso). Iconos nuevos (el resto ya
existe):

| Nombre | Uso | Descripción |
|---|---|---|
| chevron-left | botón «‹ Dispositivos» | chevrón de 6 x 10 apuntando a la izquierda |
| image | selector de fondo de la tarjeta | marco con montaña y sol |
| brand logos | chips de marca | uno por marca, monocromo (2.3), fuera de la lista de iconos de interfaz |
| battery-low | batería por debajo del 20 % | batería con una sola barra (opcional; si no, el texto «baja») |

Pestañas: Inicio `home`, Aplicaciones `grid`, Notificaciones y llamadas `bell`, Pantalla y audio `monitor`,
Dispositivo `sliders`. Chips: `usb-cable`, `wifi`, `wifi-off`/`cloud-off`, `check`, `alert`.

### 5.5 Tipografía

Los roles de 1.2 del sistema. Específico de este documento: sobre imagen se sube un peso (Normal a Medium) y se
añade sombra de texto (0 / 1 / 2 px, negro al 35 %), que se pinta como el texto desplazado 1 px con alfa
`0,35 · α` antes del texto real; el título de tarjeta es `title`; el id usa `callout` con tracking +0,1 px para
que las series de letras y números no se pegan; los números de batería y de tiempo, en celdas fijas.

### 5.6 Modo oscuro

Todos los tokens vienen del tema (1.3). En oscuro: película sobre la imagen del 14 %, borde con filo claro,
sombras más profundas (1.4), el degradado de la marca un 10 % más oscuro, `FupTabBar` con la píldora en
`tint(accent)` al 20 %. Las imágenes del usuario no se invierten.

### 5.7 Tinte de la cabecera de la vista

La fila H y la fila T pintan, al fondo, el fondo de pantalla (o el degradado de la marca) ampliado: se escala la
imagen a 1/8, se reescala con suavizado al ancho de la ventana (efecto de desenfoque barato, sin
`QGraphicsBlurEffect`), se recorta a los primeros 88 px y se cubre con `background` al 78 % con un degradado a
`background` al 100 % en el borde inferior (alto 88 a 108). Resultado: continuidad visual con la tarjeta elegida,
sin cambiar el contraste del texto de cabecera: el peor caso (imagen negra en oscuro, imagen blanca en claro) da
`label` sobre un fondo compuesto con el 78 % de `background`, por encima de 7:1. Movimiento reducido o
transparencia reducida: sin tinte.

### 5.8 Movimiento reducido y accesibilidad

- `FupTheme::reducedMotion()` decide, como en 3.3 del sistema. Sustituciones: sin escala, sin paralaje, sin
  pulso, fundidos de 150 ms (120 ms en el Launchpad), sin retardo entre tarjetas.
- VoiceOver / Narrador / Orca: la tarjeta y sus acciones tienen `accessibleName` completo (2.6), el orden de foco
  es el visual, cada pestaña anuncia su nombre y «pestaña %1 de %2», el cambio de pestaña anuncia el título de la
  página. La imagen de fondo y el tinte son decorativos (`accessibleName` vacío).
- Zonas mínimas de clic: tarjeta completa, botones 28 x 28 como mínimo, filas de 44.
- Fuentes grandes: los alturas de chips y filas se pasan a mínimos; con texto muy grande la rejilla de tarjetas
  pasa a una columna (`n = 1`).
- Color nunca como única señal: glifo y texto en todos los estados.

### 5.9 Resumen de lo que pide código nativo

| Función | Plataforma | Archivo | Para |
|---|---|---|---|
| `setDockVisible(bool)` (política de activación) | macOS | `mac_effects.mm` | 3.4 |
| Aplicar `NSVisualEffectView` por región | macOS | `mac_effects.mm` (ya descrito en 2.2 del sistema) | 4.2, 5.2 |
| Colección de comportamiento del Launchpad (aparece sobre apps a pantalla completa y en el espacio activo: `canJoinAllSpaces`, `fullScreenAuxiliary`; panel no activante hasta teclear) | macOS | `mac_effects.mm` | 4 |
| Geometría del icono de la barra de menús (si `QSystemTrayIcon::geometry()` no basta) y clic izquierdo/derecho por separado | macOS | `mac_effects.mm` (NSStatusItem propio) | 4.1, 3.3 |
| `UNUserNotificationCenter` completo | macOS | `mac_notifications.mm` | 6 |
| `reduceMotion`, `reduceTransparency`, `increaseContrast`, `observeAccessibility` | macOS | `mac_effects.mm` | 5.8 |
| `hapticLevelChange` | macOS | `mac_effects.mm` | 2.6 |
| Mica / Acrylic (`DwmSetWindowAttribute`) | Windows | `win_effects.cpp` | 5.2 (P3) |
| Notificaciones con acciones por D-Bus | Linux | `QtDBus`, sin `.mm` | 6.6 (P3) |

## 6. Notificaciones nativas con acciones (macOS)

### 6.1 Alcance

- Qué: el estilo «Notificación del sistema» de `ui/notificationStyle` pasa a usar el Centro de Notificaciones de
  macOS con acciones y respuesta en línea. Hoy ese estilo usa mensajes de bandeja sin acciones (`QSystemTrayIcon::showMessage`).
- Dónde: solo macOS (`UserNotifications.framework`, `UNUserNotificationCenter`), en `mac_notifications.mm`,
  con interfaz C++ sin Objective-C en la cabecera. Windows y Linux conservan los popups propios (6.5 del
  sistema de diseño); Linux por D-Bus queda en P3.
- Las llamadas se quedan en `CallPopup`: una llamada necesita botones persistentes, cronómetro y estado vivo, que
  una notificación del sistema no puede actualizar.

### 6.2 Cómo se ve en macOS

El aspecto lo dibuja el sistema; FUP decide el contenido. Dependiendo del ajuste del usuario en Ajustes del
Sistema > Notificaciones > FUP (Banners o Alertas), las acciones se presentan así:

```
 Banner (por defecto)                                  Al pasar el puntero o pulsar la flecha
 +-------------------------------------------+         +-------------------------------------------+
 | [icono FUP]  FUP                    ahora |         | [icono FUP]  FUP                    ahora |
 |  Ana López                       [thumb]  |   -->   |  Ana López                       [thumb]  |
 |  Chat · Pixel de Ana                      |         |  Chat · Pixel de Ana                      |
 |  ¿Cenamos hoy?                            |         |  ¿Cenamos hoy?                            |
 +-------------------------------------------+         |  [ Responder ] [ Marcar leído ] [ Más ⌄ ]  |
                                                       +-------------------------------------------+

 Alerta (permanente hasta que el usuario actúa)
 +-------------------------------------------+
 | [icono FUP]  Ana López                    |
 |  Chat · Pixel de Ana                      |
 |  ¿Cenamos hoy?                            |
 |  [ Responder ]  [ Marcar leído ]  [ Más ⌄ ]|
 +-------------------------------------------+

 Responder en línea (tras pulsar «Responder»; el sistema abre el campo en la misma notificación)
 +-------------------------------------------+
 | [icono FUP]  Ana López                    |
 |  ¿Cenamos hoy?                            |
 |  +-------------------------------+ [Enviar]|
 |  | Escribe una respuesta         |         |
 |  +-------------------------------+         |
 +-------------------------------------------+
```

El sistema decide cuántas acciones se muestran sin desplegar, el orden visual y la animación; FUP no dibuja el banner
ni lo anima. «thumb» es el icono de la app del teléfono como adjunto (6.3).

### 6.3 Correspondencia del contenido

| Dato de la notificación del teléfono | Campo de `UNMutableNotificationContent` |
|---|---|
| título | `title` (recortado a 120 caracteres, texto plano) |
| app y dispositivo | `subtitle`: «%app · %dispositivo» (el dispositivo solo si hay dos o más conocidos) |
| texto | `body` (recortado a 500, texto plano, sin saltos de control) |
| icono de la app | `UNNotificationAttachment` con el PNG del icono (copia en un directorio temporal; el sistema lo mueve) como miniatura; fallo al crear el adjunto: se omite |
| identidad `deviceId/key` | `identifier` (una actualización con la misma clave reemplaza la anterior en lugar de apilar otra) |
| paquete | `threadIdentifier` = `deviceId/pkg` (agrupa por app y dispositivo en el Centro de Notificaciones) |
| `postTime` | `date` (el sistema lo muestra como «hace 2 min») |
| `ongoing` | no se entregan (se mantiene la regla actual de `NotificationHelper::parse`) |
| sonido | sin sonido por defecto (el teléfono ya suena; decisión abierta 9) |
| nivel de interrupción | `active` (no `timeSensitive`: requiere una entitlement) |

Los textos del teléfono son de confianza cero: texto plano siempre, sin enlaces, sin marcado. Nunca se registra el
cuerpo ni la respuesta (se conserva la regla del proyecto).

### 6.4 Categorías, acciones y respuesta

- Las acciones de macOS se registran por categoría (`UNNotificationCategory`) antes de entregar la notificación, no
  por notificación. Como las acciones vienen del teléfono (títulos propios, cantidad variable), FUP define una
  categoría por firma de acciones: firma = lista ordenada de títulos normalizados más si hay respuesta.
  Identificador de categoría `fup.act.<hash corto>`. Se conservan las 32 más recientes (LRU); al cambiar el
  conjunto se vuelve a llamar a `setNotificationCategories` con la unión de las vivas (esa llamada reemplaza, no suma).
- Acciones: `identifier` = `act:<índice>` (nunca el título), título = el del teléfono recortado a 24
  caracteres, sin icono (los `UNNotificationActionIcon` se omiten en esta fase), opciones: ninguna (no abre la
  app, no requiere desbloqueo; el trabajo ocurre en el teléfono). Máximo 4 acciones por notificación; las demás se
  descartan en el escritorio y siguen disponibles en el teléfono. Que el sistema muestre menos en un banner
  estrecho es normal (menú «Más»); sin verificar con 4.
- Respuesta en línea: si el teléfono declara una acción con campo de texto (`remoteInput`), FUP la registra como
  `UNTextInputNotificationAction` con `buttonTitle` «Enviar» y `textInputPlaceholder` «Escribe una respuesta»
  (texto fijo propio, no del teléfono). Es la acción que el sistema abre en línea (el campo y el botón son del sistema).
- Respuesta del usuario: el delegado recibe `didReceiveNotificationResponse`; con `act:<n>` se envía el comando
  `notification_action` del canal WebSocket (la misma ruta que los botones de los popups) y con texto se envía con
  `reply`; el envío vacío o de solo espacios se ignora, como en los popups. Si el canal está caído o el dispositivo
  sin conexión, el sistema ya cerró la notificación: FUP muestra una nueva notificación local «No se pudo enviar
  la respuesta a %1. Abre FUP para reintentar.» (sin el texto de la respuesta).
- Descartar: cuando el teléfono descarta una notificación, `removeDeliveredNotifications(withIdentifiers:)`. Cuando
  el usuario descarta una en macOS (deslizar o «Cerrar»), `didDismiss` y FUP envía `dismiss` al teléfono si el
  ajuste existe hoy en los popups.
- Acción por defecto (clic en el cuerpo): abre el Centro de control en la vista del dispositivo (estado
  3.3) o, si el teléfono no manda un destino, solo activa FUP en segundo plano sin ventana. Decisión: abrir la
  vista del dispositivo en Inicio.

### 6.5 Permisos y respaldo

- Pedir autorización (`requestAuthorization`, alerta, sonido) la primera vez que el usuario elige «Notificación del sistema» o
  al primer aviso en ese estilo, nunca al arrancar. Antes del aviso del sistema, una `FupSheet` propia explica
  para qué (una frase y un botón «Continuar»).
- Estado en la pestaña Notificaciones y llamadas, grupo «Notificaciones del sistema» (`FupStatusRow`):
  «Permitidas», «Denegadas» (con «Abrir Ajustes del Sistema»: `x-apple.systempreferences:com.apple.Notifications-Settings.extension`,
  sin verificar la URL en cada versión) o «Sin decidir».
- Si se deniegan o la autorización no es posible (compilación sin firma válida: puede fallar, sin verificar), FUP
  cae solo al estilo de popup propio y lo dice una vez con un `FupBanner` en esa pestaña. Nunca se pierde una notificación.
- «Pausar ventanas emergentes» (`ui/popupsPaused`) también pausa las nativas: se dejan de entregar y no se
  acumulan.
- Con «No molestar» o un Modo de concentración activos, el sistema decide; FUP no lo elude.

### 6.6 Otras plataformas

| Plataforma | Estilo | Acciones y respuesta |
|---|---|---|
| Windows | popups propios (6.5 del sistema de diseño) | botones en fila y campo de respuesta en línea con `FupTextField` y botón primario de 26; toast nativo con acciones (WinRT) queda fuera de alcance |
| Linux | popups propios | igual; notificaciones por `org.freedesktop.Notifications` con acciones, y campo de respuesta donde el servidor lo soporte (`inline-reply`), en P3 |

Aspecto del popup propio (ya diseñado en 6.5 del sistema de diseño, para referencia):

```
 +--------------------------------------------------+
 | [icono 40]  Ana López                      14:32 [x]|
 |             ¿Cenamos hoy?                          |
 |             [ Responder ] [ Marcar leído ]         |
 |  +----------------------------------+ [ Enviar ]  |   aparece al pulsar «Responder» (fundido y altura animada)
 |  | Escribe una respuesta            |             |
 |  +----------------------------------+             |
 +--------------------------------------------------+
```

## 7. Reparto para valeria-A, B, C y E

La división sigue costuras de archivo para trabajar en paralelo sin chocar. Los nombres de letras son los de tu
encargo; si tu reparto es otro, mantén las costuras.

| Quién | Entrega | Archivos probables | Depende de |
|---|---|---|---|
| A | Lista de dispositivos, tarjeta, vista de dispositivo con pestañas, transiciones, tinte, estados vacíos | `device_center.*`, `device_card_widget.*`, `device_settings_panel.*`, `ui/fup_tab_bar.*` (nuevo), cambios en `mainwindow.*` (pestaña Inicio) | datos de 2.1 (de D) |
| B | Ciclo de vida: política de activación, `closeEvent`, arranque con y sin ventana, atajos, `info_mac.plist`, Dock y bandeja, `Application` (`fup://home`, `--background`) | `main.cpp`, `application.*`, `mainwindow.*` (cierre), `ui/mac_effects.mm`, `info_mac.plist`, `FUP.pro` | nada |
| C | Launchpad: popup anclado, contenido, animación, cierre | `launchpad_*`, `ui/mac_effects.mm` (colección de comportamiento), `main.cpp` (clic del icono) | B (señal del icono, `setDockVisible` no necesaria) |
| E | Notificaciones nativas con acciones y estado de permiso | `mac_notifications.{h,mm}`, `notificationhelper.*`, `notification_popup.*` (respaldo), pestaña Notificaciones y llamadas | contrato de acciones ya existente |
| D (sin asignar en el encargo) | Datos de la tarjeta: propiedades `getprop` y nombre del dispositivo, catálogo de marcas, canal del fondo de pantalla (lucia define el contrato; valeria Android lo implementa) | `Device.*`, `device_profiles.*`, `server.*`, `ws_command_server.*`, `server/.../MsgHelper.kt` | decisión 5 |

Acuerdos entre A, B, C y E:

- `ControlCenterWindow::showList()`, `showDevice(id, tab)` y `hideToBackground()` son la única interfaz de ventana
  que usan B y C.
- B es el dueño de `setDockVisible`; A y C no tocan la política de activación.
- E notifica al Centro de control con la señal `openDeviceRequested(id)`; A la conecta a `showDevice(id, Inicio)`.
- Textos en la tabla de 9; diego genera `fup_es.ts` y `fup_en_US.ts`.

## 8. Prioridades

P0 (sin esto no hay producto nuevo):
1. Ciclo de vida (3): Centro de control oculto por defecto en lanzadores y autoarranque, cerrar oculta del Dock,
   minimizar lo mantiene, política de activación en macOS.
2. Lista de dispositivos como ventana principal y vista de dispositivo con pestañas; Inicio sin combo, sin botón
   Launchpad y sin recargar lista (1).
3. Tarjeta con título (nombre del dispositivo), subtítulo (id), estados y degradado de la marca, con el contraste
   de 2.4; sin imagen todavía.
4. Menú de bandeja ajustado: «Abrir FUP».

P1:
5. Marca por modelo y logos (2.3), con respaldo de texto.
6. Fondo de pantalla del dispositivo: contrato, caché, interruptor, fundido (2.2).
7. Launchpad como popup anclado, sin botón de cerrar, con todas las vías de cierre (4).
8. Notificaciones nativas con acciones y respuesta, permiso y respaldo (6).
9. Pestañas Aplicaciones, Notificaciones y llamadas, Pantalla y audio y Dispositivo con sus claves (1.4).

P2:
10. Material nativo en macOS (Launchpad ya en P1) y tinte de cabecera (5.7).
11. Paralaje y brillo de hover, entrada escalonada de tarjetas, pulso de conexión (2.7, 5.1).
12. Anclaje en el icono con clic izquierdo/derecho separados por NSStatusItem propio si `QSystemTrayIcon` no basta (4.1).
13. Banner de bandeja ausente en Linux (3.6).

P3:
14. Mica en Windows, notificaciones de Linux por D-Bus, historial de notificaciones, reordenar tarjetas, menú del Dock
    con accesos (Abrir Launchpad, dispositivos).

## 9. Textos nuevos (`tr("English", "id")`)

Español neutral con tuteo. Los ids existentes (`empty.nodevice.*`, `ob.*`, `home.*`, `ui.*`) se reutilizan.
«numerus» = usa `%n`.

| Id | Español | English |
|---|---|---|
| `cc2.list.title` | Dispositivos | Devices |
| `cc2.list.summary` | %n dispositivo(s) · %1 conectado(s) | %n device(s) · %1 connected |
| `cc2.add` | Agregar dispositivo | Add device |
| `cc2.add.tip` | Agregar dispositivo (%1) | Add device (%1) |
| `cc2.back` | Dispositivos | Devices |
| `cc2.back.tip` | Volver a la lista de dispositivos (%1) | Back to the device list (%1) |
| `cc2.tab.home` | Inicio | Home |
| `cc2.tab.apps` | Aplicaciones | Apps |
| `cc2.tab.notifications` | Notificaciones y llamadas | Notifications and calls |
| `cc2.tab.display` | Pantalla y audio | Display and audio |
| `cc2.tab.device` | Dispositivo | Device |
| `cc2.tab.n` | Pestaña %1 de %2 | Tab %1 of %2 |
| `cc2.device.gone` | %1 ya no está en la lista | %1 is no longer in the list |
| `cc2.card.usb` | USB | USB |
| `cc2.card.wifi` | Wi-Fi | Wi-Fi |
| `cc2.card.offline` | Sin conexión | Offline |
| `cc2.card.paired` | Emparejado | Paired |
| `cc2.card.nocompanion` | Sin app FUP | No FUP app |
| `cc2.card.unpaired` | No emparejado | Not paired |
| `cc2.card.legacy` | App antigua | Old app |
| `cc2.card.pairing` | Emparejando... | Pairing... |
| `cc2.card.unauthorized` | Autoriza en el teléfono | Allow on the phone |
| `cc2.card.seen` | Visto el %1 | Last seen %1 |
| `cc2.card.battery` | %1 % | %1% |
| `cc2.card.battery.low` | %1 % · baja | %1% · low |
| `cc2.card.action.setup` | Configurar | Set up |
| `cc2.card.action.pair` | Emparejar | Pair |
| `cc2.card.action.reconnect` | Reconectar | Reconnect |
| `cc2.card.open` | Abrir | Open |
| `cc2.card.open.launchpad` | Abrir Launchpad | Open Launchpad |
| `cc2.card.edit` | Cambiar nombre e icono... | Change name and icon... |
| `cc2.card.hint` | Pulsa para abrir. Menú contextual con más opciones. | Press to open. Context menu has more options. |
| `cc2.wallpaper.use` | Usar el fondo de pantalla del dispositivo | Use the device wallpaper |
| `cc2.wallpaper.note` | Se guarda solo en este equipo y se borra al olvidar el dispositivo. | Stored only on this computer and removed when you forget the device. |
| `cc2.wallpaper.choose` | Elegir imagen... | Choose image... |
| `cc2.copy.id` | Copiar identificador | Copy identifier |
| `cc2.copied` | Copiado | Copied |
| `cc2.close.hint.mac` | FUP sigue en la barra de menús para sincronizar tu teléfono. Haz clic en su icono para abrir el Launchpad. | FUP keeps running in the menu bar to sync your phone. Click its icon to open the Launchpad. |
| `cc2.close.hint.win` | FUP sigue en la bandeja para sincronizar tu teléfono. Si no ves el icono, arrástralo fuera del desbordamiento. | FUP keeps running in the tray to sync your phone. If you cannot see the icon, drag it out of the overflow. |
| `cc2.close.hint.linux` | FUP sigue en la bandeja para sincronizar tu teléfono. | FUP keeps running in the tray to sync your phone. |
| `cc2.notray.banner` | FUP no encuentra un área de notificación. Instala la extensión AppIndicator o deja esta ventana minimizada. | FUP cannot find a notification area. Install the AppIndicator extension or leave this window minimized. |
| `cc2.tray.open` | Abrir FUP | Open FUP |
| `cc2.bg.error` | No se pudo abrir %1. Abre FUP para ver el motivo. | Could not open %1. Open FUP to see why. |
| `lp2.search` | Buscar aplicaciones | Search apps |
| `lp2.pinned` | Fijadas | Pinned |
| `lp2.all` | Todas las apps | All apps |
| `lp2.settings` | Ajustes del Launchpad... | Launchpad settings... |
| `lp2.style.grid` | Cuadrícula | Grid |
| `lp2.style.list` | Lista | List |
| `lp2.device.switch` | Cambiar de dispositivo | Switch device |
| `nat.perm.title` | Notificaciones del sistema | System notifications |
| `nat.perm.allowed` | Permitidas | Allowed |
| `nat.perm.denied` | Denegadas | Denied |
| `nat.perm.undecided` | Sin decidir | Not decided |
| `nat.perm.open` | Abrir Ajustes del Sistema | Open System Settings |
| `nat.perm.intro` | FUP necesita tu permiso para mostrar las notificaciones de tu teléfono en el Centro de Notificaciones. | FUP needs your permission to show your phone's notifications in Notification Center. |
| `nat.perm.fallback` | Las notificaciones del sistema están desactivadas. FUP usa sus ventanas emergentes. | System notifications are off. FUP is using its own popups. |
| `nat.action.send` | Enviar | Send |
| `nat.action.placeholder` | Escribe una respuesta | Type a reply |
| `nat.reply.failed` | No se pudo enviar la respuesta a %1. Abre FUP para reintentar. | Could not send the reply to %1. Open FUP to try again. |

## 10. Decisiones abiertas

Cada una con la recomendación de este diseño. Quien decide: producto (nuria o el usuario), salvo indicación.

1. Nombre visible de «Inicio» (7 de `design_desktop_ui.md`) como «Launchpad». Recomendación: sí, para no chocar con la
   pestaña «Inicio». Implica tocar los textos `home.*` (solo el español e inglés visible, no los ids) y la
   documentación del manual (carmen).
2. Con un solo dispositivo, ¿la lista se salta? Recomendación: no (consistencia y estado de un vistazo). Alternativa:
   entrar directamente en el único dispositivo conectado y dejar «‹ Dispositivos» para volver.
3. Recordar la última pestaña por dispositivo. Recomendación: no entre sesiones; sí mientras la ventana siga abierta.
4. «Sin acción de recargar lista»: este documento entiende la lista de dispositivos (F5, `actionReload_list`) y mantiene
   «Actualizar lista de aplicaciones» (menú contextual del fondo y Cmd/Ctrl+R). Si el encargo incluía también esa, se retira y
   se deja solo la automática; no cambia el diseño del resto.
5. Fondo de pantalla del dispositivo: (a) cambio de contrato con una capacidad nueva `wallpaper` (lucia + valeria
   Android); (b) si Android permite leerlo sin un permiso intrusivo (sin verificar); (c) privacidad: activado por defecto
   con interruptor (recomendado, es lo pedido) u opt-in en la pestaña Dispositivo. Si (b) falla, se queda el degradado
   y la imagen elegida a mano; el resto del diseño no cambia.
6. Logos de marca: ¿los dibuja image-designer como marcas simplificadas y monocromas, se omiten y se usa el nombre en
   texto, o se compra o licencia un conjunto? Recomendación: comenzar sin logos (respaldo de texto y glifo, ya
   definido) y añadirlos cuando producto confirme el origen.
7. Reordenar tarjetas a mano. Recomendación: no en esta fase; el orden automático es predecible.
8. `LSUIElement = true` en el `Info.plist` (recomendado, sin parpadeo del Dock al lanzar) frente a bajar la política de
   activación al arrancar. Afecta a cómo se ve «Abrir FUP desde Finder» (el Centro de control aparece tras el margen
   de gracia de 350 ms). Valeria-B lo mide en una máquina real antes de fijarlo.
9. Sonido de las notificaciones nativas. Recomendación: sin sonido (el teléfono ya suena), con interruptor global
   «Reproducir sonido» desactivado.
10. Launchpad único (cuadrícula y lista) sin la «Cuadrícula grande» a casi pantalla completa. Recomendación: sí, es lo
    que pide «tipo menú». Si hay usuarios del estilo grande, se mantiene como tercer contenido sin ocultarse al perder el foco.
11. El tinte de la cabecera (5.7) sobre el fondo de pantalla: puede ser un detalle caro si molesta en rendimiento de
    redimensionado. Recomendación: P2, con el interruptor global «Reducir transparencia».
12. Si la prueba de macOS demuestra que `QSystemTrayIcon` no distingue clic izquierdo y derecho cuando tiene
    `setContextMenu`, hay que pasar a un `NSStatusItem` propio (P2) o aceptar «clic abre el menú, con “Abrir
    Launchpad” como primera entrada» como solución provisional.

## 11. Sin verificar (resumen)

Nada de esto se ha compilado ni ejecutado:

- Alternar la política de activación en macOS con Qt 5.15 sin artefactos de Dock, menú o foco (3.4).
- `QSystemTrayIcon::geometry()` válido en macOS, Windows y Linux; clic izquierdo y derecho separados en macOS (4.1).
- Cierre del popup por pérdida de foco en macOS con una app en `.accessory` y el antiparpadeo de 250 ms (4.4).
- Posición absoluta del Launchpad en Wayland (4.1).
- Lectura del fondo de pantalla desde Android y su permiso en cada versión (2.2).
- Máximo de acciones visibles por el sistema y comportamiento con 4 acciones; categorías dinámicas con la
  limitación de reemplazo de `setNotificationCategories`; autorización de `UserNotifications` con una compilación
  firmada ad hoc (6.4, 6.5).
- URL de apertura de Ajustes del Sistema por versión de macOS (6.5).
- Contraste de los glifos `success` sobre el chip con el tema real (2.4: queda en el límite de 3:1).
- Colores de marca de 2.3: son aproximados.
- Rendimiento de la rejilla de tarjetas con imágenes de 720 x 450 en equipos lentos (caché de recorte por tamaño
  y `dpr`; 2.2).
