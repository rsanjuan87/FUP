# Diseño de la interfaz de escritorio de FUP

Documento de diseño para valeria (implementación en Qt Widgets 5.15, C++17). Sin tecnología web ni
framework de dibujo propio. macOS primero; Windows y Linux deben verse bien sin cambios de código.
Claro y oscuro salen de la paleta del sistema (`QPalette`), nunca de colores fijos.

Estado del código revisado: `mainwindow.ui` (rejilla de `QToolButton` dentro de `WrapLayout`, combo de
dispositivos, barra de herramientas), `mainwindow.cpp` (menú de bandeja con textos en español sin `tr()`),
`configdialog.cpp/.ui` (dos pestañas "Main" y "Devices" más un formulario añadido por código),
`device_status_widget.cpp` (franja de emparejamiento de 28 px), `popup_style.*` (tamaños y glifos dibujados
en código). Lo que ya funciona se conserva: `WrapLayout`, `DeviceStatusWidget`, los glifos de `popup_style`,
los ids de `tr()` de popups y llamadas, y los tres ajustes de notificaciones.

## 0. Convenciones del documento

- Los textos van como `tr("English source", "id")`, igual que el código actual. El id es el segundo
  argumento. Todas las cadenas nuevas están en la tabla de la sección 6 (id, español, inglés). En los
  wireframes el texto corto aparece literal en español y el largo aparece como `{id}`.
- Español neutral, tuteo, masculino genérico, sin voseo. Comillas angulares «así» para nombres de ajustes del
  teléfono. Las cadenas con cantidad usan plural de Qt (`%n`), marcadas como "numerus" en la tabla.
- Los textos que vienen del teléfono (etiqueta de app, modelo) se muestran siempre como texto plano y con `&`
  duplicado (`&&`) para que no sean mnemónicos. Ya se hace así; se mantiene.
- Unidades de diseño: píxeles lógicos. Qt escala solo en HiDPI. Nada de tamaños en píxeles físicos.
- Márgenes de diálogos: 16. Separación entre grupos: 12. Separación dentro de un grupo: 6 (la misma rejilla
  de 4 y 8 que ya usa `popup_style`: `kMargin = 12`, `kGap = 8`).
- Glifos de estado: se dibujan con `popup_style::glyph(...)`. Se añaden dos al enum `Glyph`: `Check` (marca
  de verificación) y `Link` (eslabón, para el distintivo de lanzador). `Alert` ya existe. El color nunca es la
  única señal: cada estado lleva glifo y texto.

## 1. Asistente de primer arranque (QWizard)

### 1.1 Decisiones generales

- Clase `OnboardingDialog : QWizard`. Se abre solo en el primer arranque (cuando no existe la marca de
  "asistente visto" que valeria ya decida en `Config`) y bajo demanda desde Ayuda.
- Estilo: `QWizard::ModernStyle` en Windows y Linux; en macOS se deja `MacStyle` (el predeterminado). Sin
  marca de agua ni imagen de banner: la identidad es el icono de la app en `setPixmap(QWizard::LogoPixmap)`,
  48 px lógicos, y el título de página.
- Tamaño mínimo 620 x 480, modal respecto a la ventana principal, no redimensionable en alto de forma
  agresiva (`setMinimumSize`, el resto lo decide el contenido).
- Botones, textos fijos con `setButtonText`: Atrás, Siguiente, «Ahora no» (cancelar) y «Empezar» (terminar).
  El botón cancelar nunca dice "Cancelar": el asistente es opcional y no pasa nada por salir.
- `NoBackButtonOnStartPage` activo. Se usa `CustomButton1` solo en la página Teléfono («Omitir este paso»).
- Cerrar con «Ahora no», Esc o la X pide confirmación solo si está en la página Herramientas o Teléfono con
  trabajo pendiente (ver `wiz.cancel.*`). Una descarga en curso se cancela al salir y se avisa en el diálogo.
- Cada página repite arriba el número de paso en el subtítulo: «Paso 1 de 3» (`wiz.step.n`).
- Se puede volver a abrir sin repetir lo hecho: cada página detecta el estado real (herramientas ya
  instaladas, teléfono ya emparejado) y se marca completa al entrar. Si todo está listo, el asistente abierto
  desde Ayuda salta directamente a la página Listo.
- Accesibilidad: orden de foco de arriba abajo, el primer control de cada página recibe el foco al entrar,
  Intro activa el botón por defecto (Siguiente / Empezar), cada fila de estado tiene `accessibleName` completo
  («adb, Instalado por FUP, versión 35.0.2»).

### 1.2 Página Bienvenida

```
+--------------------------------------------------------------+
| [icono 48]  Bienvenido a FUP                                 |
|             Tu teléfono Android, junto a tu escritorio.     |
|--------------------------------------------------------------|
|                                                              |
|  {wiz.welcome.body}                                          |
|                                                              |
|   1  Herramientas   descarga adb y scrcpy                    |
|   2  Teléfono       activa la depuración y conecta           |
|   3  Listo          empieza a usar FUP                       |
|                                                              |
|  {wiz.welcome.note}                                          |
|                                                              |
|--------------------------------------------------------------|
|                                  [Ahora no]   [Siguiente >]  |
+--------------------------------------------------------------+
```

Los tres pasos son un `QLabel` de texto plano con sangría fija, no una lista interactiva. Sin botón Atrás.

### 1.3 Página Herramientas

Control reutilizable: `ToolsStatusWidget` (un `QWidget` con tres filas y el pie de acciones). Es el mismo
widget que usan el asistente, el diálogo «Herramientas de FUP» y la pestaña Herramientas de Ajustes, en modo
completo en los dos primeros y compacto (sin subtítulo ni descripción) en Ajustes. Así hay una sola máquina de
estados.

Cada fila es una cuadrícula de 4 columnas: glifo de estado (16 px) | nombre y detalle | estado | acción.
La barra de progreso aparece bajo el detalle solo en descarga.

```
+--------------------------------------------------------------+
| [icono 48]  Herramientas                    Paso 1 de 3      |
|             FUP usa adb, scrcpy y el servidor de scrcpy...   |
|--------------------------------------------------------------|
|  [!] adb (puente con el teléfono)                            |
|      No encontrado                         [   Descargar   ] |
|--------------------------------------------------------------|
|  [v] scrcpy (cliente de pantalla)                            |
|      Encontrado en el sistema · versión 5.1                  |
|      /opt/homebrew/bin/scrcpy      [Usar la versión de FUP]  |
|--------------------------------------------------------------|
|  [ ] Servidor de scrcpy                                      |
|      Descargando... 12,3 MB de 29,0 MB                       |
|      [#####################...............]   [  Cancelar  ]  |
|--------------------------------------------------------------|
|  2 de 3 herramientas listas                                  |
|  [Buscar de nuevo]                       [ Descargar todo ]  |
|                                                              |
|--------------------------------------------------------------|
|                          [Ahora no] [< Atrás] [Siguiente >]  |
+--------------------------------------------------------------+
```

Estados de fila. Todos los textos están en la tabla (`tool.*`).

| Estado | Glifo | Texto de estado | Botón principal | Botón secundario |
|---|---|---|---|---|
| not-found | Alert | No encontrado | Descargar | ninguno |
| found-system | Check | Encontrado en el sistema · versión %1 (más la ruta en una segunda línea gris) | ninguno | Usar la versión de FUP |
| downloading | ninguno (barra) | Descargando... %1 de %2 (luego «Comprobando la firma...» y «Instalando...») | Cancelar | ninguno |
| installed | Check | Instalado por FUP · versión %1 | ninguno | Reinstalar |
| version-mismatch | Alert | Versión incompatible: tienes la %1 y FUP necesita la %2 | Descargar la versión correcta | ninguno |
| error | Alert | No se pudo instalar, con el mensaje de la sección 2.4 debajo y «Detalles» | Reintentar | Detalles (despliega el texto técnico: URL, código, ruta) |

Reglas de la página:

- «found-system» cuenta como listo. Solo aplica a adb y scrcpy; el servidor de scrcpy siempre lo instala FUP
  (viaja con el cliente y las dos versiones deben coincidir exactamente).
- Si el cliente es del sistema y el servidor de FUP tiene otra versión, la fila del cliente pasa a
  version-mismatch con el botón «Descargar la versión correcta» (instala el cliente de FUP).
- Al entrar en la página se detecta una sola vez, sin bloquear la interfaz; mientras tanto cada fila muestra
  «Comprobando...» (`tool.state.checking`) sin botón.
- «Descargar todo» está activo si alguna fila está en not-found, version-mismatch o error. Durante las
  descargas el mismo botón pasa a «Cancelar descargas». Las descargas van una tras otra (adb, servidor,
  cliente), no en paralelo, para que la barra de cada fila sea legible y el error sea único.
- «Siguiente» se activa solo cuando las tres filas están listas (found-system o installed). Si no hay
  conexión y el usuario ya tiene las herramientas en otra ruta, sale por «Ahora no» y las indica en
  Ajustes > Avanzado; el asistente no ofrece saltar este paso para no dejar la app rota sin aviso.
- Cancelar una fila borra el archivo parcial y deja la fila en not-found (o en el estado anterior si era una
  actualización).
- Las barras usan `QProgressBar` con texto oculto (el porcentaje va en el texto de estado) y `accessibleName`
  «Progreso de la descarga de %1». Si el tamaño total es desconocido, rango 0-0 (indeterminada).

Sin conexión: si la primera petición de red falla por conexión, además del error de la fila aparece, encima
de las filas, un recuadro informativo (`QFrame` con `QPalette::AlternateBase`, glifo Alert, 12 px de
relleno):

```
+--------------------------------------------------------------+
| (!) Sin conexión a internet                                  |
|     {tool.offline.body}                                      |
|     [Reintentar]  [Abrir Ajustes]                            |
+--------------------------------------------------------------+
```

«Reintentar» repite lo que falló. «Abrir Ajustes» abre Ajustes en la pestaña Avanzado, sin cerrar el
asistente. No se hace ninguna comprobación de conexión por adelantado: el primer fallo de red es la señal.
Las filas ya instaladas siguen mostrándose como listas sin conexión.

### 1.4 Página Teléfono

Dos columnas: izquierda, los pasos para el teléfono (texto estático, desplazable si no cabe); derecha, el
estado en vivo. La lista de teléfonos se alimenta de la misma señal que ya usa la ventana principal para el
combo de dispositivos (`DevicesManager`).

```
+---------------------------------------------------------------------+
| [icono 48]  Teléfono                                  Paso 2 de 3   |
|             Prepara tu teléfono Android y conéctalo con un cable... |
|---------------------------------------------------------------------|
| 1. Activa las Opciones de      |  Teléfonos detectados              |
|    desarrollador               |  +-------------------------------+ |
|    {wiz.phone.s1.body}         |  | (v) Pixel 7                   | |
| 2. Activa la depuración por    |  |     Listo                     | |
|    USB                         |  | (!) SM-A546B                  | |
|    {wiz.phone.s2.body}         |  |     Esperando que autorices.. | |
| 3. Conecta el cable y autoriza |  +-------------------------------+ |
|    este equipo                 |                                    |
|    {wiz.phone.s3.body}         |  Estado del teléfono elegido       |
|    [Ayuda: el teléfono no...] v|  (v) Teléfono detectado            |
| 4. Instala la app FUP          |  (v) Depuración USB autorizada     |
|    {wiz.phone.s4.body}         |  ( ) App FUP instalada             |
|    [Instalar app FUP]          |  ( ) Acceso a notificaciones...    |
| 5. Concede los permisos        |  ( ) Teléfono emparejado           |
|    {wiz.phone.s5.body}         |                                    |
|    [Abrir acceso a notific...] |  [Omitir este paso]                |
|    [Permisos de llamadas...]   |                                    |
|    [Emparejar]                 |                                    |
| (i) ¿Tienes un Xiaomi, Redmi   |                                    |
|     o POCO?  {wiz.phone.xiaomi}|                                    |
|---------------------------------------------------------------------|
|                            [Ahora no] [< Atrás] [Siguiente >]       |
+---------------------------------------------------------------------+
```

Decisiones:

- Los pasos 1 a 3 son instrucciones para el teléfono, sin botones. Los pasos 4 y 5 llevan botones que
  actúan sobre el teléfono elegido y se activan solo cuando el paso anterior está cumplido en la lista de
  estado de la derecha. Los botones desactivados llevan tooltip con el motivo («Primero autoriza la
  depuración USB en el teléfono»).
- Ayuda desplegable bajo el paso 3: un `QToolButton` con flecha («El teléfono no muestra el aviso», texto
  `wiz.phone.prompt.*`) que muestra el texto debajo. Se abre solo si el teléfono lleva más de 15 segundos en
  estado «Esperando autorización».
- Nota Xiaomi: recuadro informativo fijo al final de la columna izquierda, siempre visible (no se detecta la
  marca).
- Lista de teléfonos: `QListWidget`, un elemento por teléfono con modelo (texto plano) y estado debajo, glifo
  a la izquierda. Si solo hay uno, se elige solo. Con varios, la selección es obligatoria («Elige un
  teléfono de la lista»). Vacía: texto `wiz.phone.devices.empty` centrado en gris, sin glifo.
- Estados del teléfono en la lista: Listo; Esperando que autorices la depuración en el teléfono (unauthorized);
  Sin conexión; reconecta el cable (offline); Sin permiso para usar el USB (solo Linux, «no permissions»).
- Instalar la app: botón «Instalar app FUP». Mientras instala: texto «Instalando en el teléfono...» y barra
  indeterminada, botón desactivado. Éxito: la línea «App FUP instalada» pasa a Check. Error: texto
  `wiz.phone.install.fail` bajo el botón con «Reintentar». Si esta instalación de FUP no trae el archivo de la
  app, el botón no se muestra y en su lugar aparece `wiz.phone.noapk` con glifo Alert.
- Permisos: «Abrir acceso a notificaciones» pide al teléfono que abra esa pantalla (acción ya existente en el
  receptor de broadcast) y la línea de estado se actualiza cuando el teléfono lo confirme. «Permisos de
  llamadas...» abre el `CallPermissionDialog` existente, tal cual. «Emparejar» llama a `sendPair(true)`; la
  línea «Teléfono emparejado» usa el mismo estado que `DeviceStatusWidget`.
- Siguiente se activa cuando el teléfono elegido tiene: detectado, autorizado y app instalada. El acceso a
  notificaciones y el emparejamiento quedan recomendados pero no bloquean (la franja de estado de la ventana
  principal los sigue mostrando). «Omitir este paso» (CustomButton1) salta a Listo sin condiciones y deja el
  texto de pendientes en la última página.

### 1.5 Página Listo

```
+--------------------------------------------------------------+
| [icono 48]  Todo listo                       Paso 3 de 3     |
|             FUP ya puede mostrar tu teléfono.                |
|--------------------------------------------------------------|
|  (v) Herramientas listas                                     |
|  (v) Teléfono preparado                                      |
|  (v) App FUP emparejada                                      |
|                                                              |
|  {wiz.done.body}                                             |
|  {wiz.done.hint}                                             |
|--------------------------------------------------------------|
|                                              [ Empezar ]     |
+--------------------------------------------------------------+
```

- Cada línea es Check si está cumplida y Alert con texto «pendiente» si no (`wiz.done.pending.*`); si falta
  algo se muestra además `wiz.done.pending`. Sin botón Atrás ni «Ahora no»: solo «Empezar», que cierra y
  muestra la ventana principal.
- `wiz.done.body` lleva el nombre del lugar donde vive la app según plataforma (`wiz.done.place.mac`,
  `.win`, `.linux`), elegido con `Q_OS_*`.

### 1.6 Cancelar el asistente

Diálogo `QMessageBox::Question`, botones «Salir» y «Seguir configurando» (por defecto), texto
`wiz.cancel.title` / `wiz.cancel.body`. No se pregunta en Bienvenida ni en Listo.

## 2. Estado y actualización de herramientas fuera del asistente

### 2.1 Puntos de entrada

| Dónde | Texto | Acción |
|---|---|---|
| Menú de bandeja | «Verificar herramientas...» | abre el diálogo y lanza una comprobación inmediata |
| Menú Ayuda de la ventana | «Verificar herramientas...» | igual |
| Ajustes > Herramientas | botón «Verificar ahora» | comprueba dentro de la propia pestaña (sin diálogo extra) |
| Estado vacío «Faltan herramientas» | «Instalar herramientas...» | abre el asistente en la página Herramientas |
| Aviso de actualización | clic en el globo de la bandeja o en la entrada del menú | abre el diálogo de actualización (2.3) |

Además, el menú Ayuda gana «Configurar teléfono...» (abre el asistente en la página Teléfono).

### 2.2 Diálogo «Herramientas de FUP»

`QDialog` no modal, 560 x 340, contiene `ToolsStatusWidget` en modo completo. Título `tools.dialog.title`.
Botones: «Verificar ahora» (acción) y «Cerrar» (por defecto, Esc). Al abrir se comprueba solo; mientras tanto
filas en «Comprobando...». Al terminar sin cambios, línea inferior `tools.uptodate` («Las herramientas están
al día.») con glifo Check, visible 5 s.

### 2.3 Aviso de actualización

Comprobación automática: solo si `checkUpdates` está activo; como máximo una vez cada 24 horas, al arrancar y
después cada 24 h con la app abierta. Se hace en segundo plano y sin ventana. Solo se actualizan las
herramientas instaladas por FUP; las del sistema no se tocan ni se avisa de ellas.

Si hay actualización:

1. Globo de bandeja (`QSystemTrayIcon::showMessage`, 8 s): título «Actualización de herramientas», texto
   `tools.update.tray`. Clic en el globo abre el diálogo de actualización.
2. La entrada del menú de bandeja «Verificar herramientas...» cambia a «Actualización de herramientas
   disponible...» hasta que se actualice (`tools.menu.update`).
3. No se muestra ninguna ventana por sí sola. Nunca interrumpe una llamada ni una descarga.

Diálogo de actualización (`QMessageBox`-estilo propio con `QDialog`, modal a la ventana principal, 460 de
ancho):

```
+----------------------------------------------------+
|  Actualización de herramientas disponible          |
|                                                    |
|  Hay versiones nuevas de las herramientas de FUP:  |
|    adb                  35.0.1  ->  35.0.2         |
|    scrcpy y su servidor 5.1     ->  5.2            |
|                                                    |
|  Descarga total: 42,5 MB. Se instalan en la        |
|  carpeta de FUP; tus herramientas del sistema no   |
|  se tocan.                                         |
|                                                    |
|  (!) Hay 2 ventanas del teléfono abiertas. Se      |
|      cerrarán para actualizar.      (solo si hay)  |
|                                                    |
|                       [Más tarde] [Actualizar ahora]|
+----------------------------------------------------+
```

- Botón por defecto: «Actualizar ahora» (con ventanas abiertas su texto es «Cerrar ventanas y actualizar»).
- Se puede posponer: «Más tarde» cierra el diálogo; el aviso vuelve en la siguiente comprobación (24 h) o al
  reiniciar FUP. No hay «omitir esta versión» (no se crea ningún ajuste nuevo).
- Esc equivale a «Más tarde».
- Durante la actualización el diálogo pasa a mostrar las filas con barras (mismo `ToolsStatusWidget`), el
  botón «Más tarde» desaparece y queda «Cancelar descargas». Al terminar: `tools.update.done` y botón
  «Cerrar».
- Cliente y servidor se actualizan siempre juntos (misma versión exacta). Si falla uno, no se instala
  ninguno de los dos y se dice (`tool.err.pair_kept`).
- Actualización obligatoria: si la fila está en version-mismatch no es una mejora sino una reparación. Mismo
  diálogo con título `tools.update.required.title`, cuerpo `tools.update.required.body` y botones
  «Cerrar» y «Actualizar ahora» (por defecto). Mientras no se repare, la ventana principal muestra el estado
  vacío «Faltan herramientas» en la variante de reparación (2.5) y no deja abrir apps.

### 2.4 Mensajes de fallo

Aparecen bajo la fila afectada (texto plano, glifo Alert, `Detalles` despliega URL, código HTTP o ruta).
Siempre terminan con lo que ocurre con lo instalado y qué hacer a continuación. Textos exactos en la tabla.

| Causa | Id | Cuándo |
|---|---|---|
| Red | `tool.err.network` | sin conexión, DNS, tiempo agotado, corte a mitad |
| HTTP | `tool.err.http` | el servidor responde distinto de 200 |
| Firma | `tool.err.hash` | el SHA-256 no coincide. Se borra el archivo, no se instala nada |
| Disco | `tool.err.disk` | sin espacio o sin permiso de escritura |
| Extracción | `tool.err.extract` | zip o tar dañados |
| Plataforma | `tool.err.platform` | el manifiesto no trae paquete para este sistema |
| Manifiesto | `tool.err.manifest` | JSON ilegible o esquema desconocido |
| Ocupado | `tool.err.busy` | hay ventanas abiertas con la herramienta (solo al actualizar fuera de «Cerrar ventanas y actualizar») |
| Par | `tool.err.pair_kept` | se añade tras otro error cuando cliente y servidor van juntos |

En todos los casos de actualización se añade `tool.err.kept` («Se mantiene la versión anterior.»). Un error
de firma nunca ofrece «instalar de todos modos».

### 2.5 Variante de reparación en la ventana principal

Si faltan herramientas o hay una incompatible, la ventana principal muestra el estado vacío «Faltan
herramientas» (sección 4.5) con el botón «Instalar herramientas...» que abre el diálogo de 2.2 (no el
asistente completo cuando el asistente ya se completó antes).

## 3. Menús contextuales

### 3.1 Menú del botón de una app

Se abre con clic derecho, Menú/Shift+F10 con el botón enfocado o pulsación larga del trackpad. Un solo
`QMenu` por apertura (se construye al vuelo, `deleteLater` al cerrar). La acción por defecto (Abrir) va en
negrita.

```
+------------------------------------+
| Abrir                      Intro   |   (negrita)
| Abrir como pantalla del teléfono   |   Mayús+Intro
|------------------------------------|
| Agregar lanzador                   |   o "Quitar lanzador"
| Copiar enlace fup://         Ctrl+C|
+------------------------------------+
```

| Entrada | Habilitada cuando | Efecto | Comentario en el pie |
|---|---|---|---|
| Abrir | teléfono conectado y herramientas listas | igual que clic | ninguno (la ventana abre) |
| Abrir como pantalla del teléfono | igual, y la app no está ya abierta como ventana | abre la app en la pantalla principal reflejada en lugar de una pantalla virtual (equivale a modo coherencia desactivado solo para esta vez) | «Abriendo %1 en la pantalla del teléfono...» |
| Agregar lanzador | la plataforma lo admite (`isSupported()`) y la app no tiene lanzador | crea el lanzador nativo de esa app | «Lanzador creado: %1» (4 s) |
| Quitar lanzador | misma app con lanzador | quita solo ese lanzador | «Lanzador quitado: %1» (4 s) |
| Copiar enlace fup:// | siempre | copia `fup://launch?device=...&pkg=...` al portapapeles | «Enlace copiado» (3 s) |

Reglas:

- La entrada de lanzador es una sola y cambia de texto según el estado: nunca hay las dos a la vez.
- Si la plataforma no admite lanzadores nativos (`isSupported()` falso), las entradas de lanzador no se
  muestran (no se deshabilitan: no hay forma de arreglarlo desde la interfaz).
- Si el teléfono está desconectado: Abrir y Abrir como pantalla del teléfono van deshabilitadas, con tooltip
  «Conecta el teléfono para abrir esta app». Copiar enlace sigue activo.
- Un fallo al crear o quitar el lanzador muestra `msg.launcher.fail` en el pie durante 8 s y, si el error es
  de permisos de carpeta, un `QMessageBox::warning` con el detalle del writer.
- El menú se cierra siempre antes de ejecutar la acción, para que el foco vuelva al botón.

Marca de app con lanzador:

- Distintivo de 14 px (lógicos) en la esquina inferior derecha del icono, círculo con el fondo de la ventana y
  glifo `Link` dentro, dibujado en código y compuesto sobre el pixmap del icono (no se guarda en disco).
  Forma y posición distintas de cualquier otro estado, así no depende del color.
- Tooltip: nombre de la app y, en segunda línea gris, «Tiene lanzador».
- `accessibleName`: «%1, con lanzador» (`ui.app.with_launcher`).
- Se actualiza en el momento de crear o quitar, sin recargar toda la rejilla.

### 3.2 Menú del fondo de la rejilla

Se abre con clic derecho en el espacio vacío del área de apps (incluido el estado vacío con la lista cargada).

```
+------------------------------------+
| Agregar todos los lanzadores       |
| Quitar todos los lanzadores        |
|------------------------------------|
| Actualizar lista de aplicaciones   |   Ctrl+R
+------------------------------------+
```

| Entrada | Habilitada cuando | Confirmación | Comentario en el pie |
|---|---|---|---|
| Agregar todos los lanzadores | plataforma admite, hay apps y alguna sin lanzador | si faltan más de 15, diálogo de confirmación con el número y la ubicación; si son 15 o menos, directo | durante: «Creando lanzadores... %1 de %2» (mensaje persistente, sin vencimiento); al final: «%n lanzador(es) creado(s)» o, si hubo fallos, «Se crearon %1 de %2 lanzadores; %3 fallaron» |
| Quitar todos los lanzadores | alguno existe | siempre confirma (botón por defecto: Cancelar) | «%n lanzador(es) quitado(s)» |
| Actualizar lista de aplicaciones | teléfono conectado | ninguna | «Actualizando lista de aplicaciones...» y luego «Lista actualizada: %n aplicación(es)» |

- Las dos primeras no se muestran si la plataforma no admite lanzadores. El número de apps afectadas se
  calcula con las apps visibles tras el filtro de búsqueda: si hay un filtro activo, "Agregar todos" actúa
  sobre las apps filtradas y el diálogo lo dice («%n aplicación(es) de la búsqueda actual»); sin filtro, sobre
  todas.
- Deshabilitada con tooltip: «Agregar...» cuando todas ya tienen («Todas las apps ya tienen lanzador»);
  «Quitar...» cuando ninguna lo tiene («Ninguna app tiene lanzador»).
- El trabajo de muchos lanzadores va fuera del hilo de la interfaz; el menú de fondo y los menús de botón
  quedan deshabilitados mientras corre, y Esc no lo cancela (la operación es corta y atómica por lanzador).

### 3.3 Menú de la bandeja (para que cuadre con lo anterior)

Orden final, con todos los textos pasados por `tr()` (hoy están en español literal):

```
  Pixel 7 - Conectado              (deshabilitada, solo informa)
  Mostrar lanzador                 (acción por defecto)
  Reconectar
  ----------------------------------
  Mostrar notificaciones           (casillas existentes)
  Pausar ventanas emergentes de notificaciones
  Permisos de llamadas...
  ----------------------------------
  Agregar todos los lanzadores     (solo si isSupported)
  Quitar todos los lanzadores
  ----------------------------------
  Verificar herramientas...
  Ajustes...
  ----------------------------------
  Salir
```

Los ids existentes (`ui.show_notifications`, `ui.popups.pause`, `call.perm.menu`) se conservan. En macOS el
menú de bandeja no incluye «Ajustes...» si el menú de la aplicación ya lo ofrece (la ventana principal define
`QAction::PreferencesRole`); en Windows y Linux sí.

## 4. Ventana principal

### 4.1 Estructura

```
+------------------------------------------------------------------+
| (barra de herramientas existente, iconos 24, solo icono)         |
|------------------------------------------------------------------|
| [ Pixel 7  v ]                              Batería 82 %         |  cabecera
| (v) Conectado                                       [Desvincular]|  DeviceStatusWidget
| [Q Buscar aplicaciones                              (x)]         |  búsqueda
|------------------------------------------------------------------|
|  +------+  +------+  +------+  +------+  +------+  +------+      |
|  | icono|  | icono|  | icono|  | icono|  | icono|  | icono|      |  rejilla
|  | Nombre| | Nombr...| Chat  |  | Mapas |  | ...  |  | ...  |      |
|  +------+  +------+  +------+  +------+  +------+  +------+      |
|  ...                                                             |
|------------------------------------------------------------------|
| Lanzador creado: Mapas                              42 aplicaciones|  pie
+------------------------------------------------------------------+
```

- Se mantienen la barra de menús (Archivo, Dispositivos, Ayuda) y la barra de herramientas. Cambios mínimos:
  - Ayuda gana «Verificar herramientas...» y «Configurar teléfono...».
  - Roles de menú de macOS (hoy mal puestos): `actionSettings` -> `PreferencesRole`; `actionClear_cache` ->
    `NoRole` (hoy es `AboutQtRole` y macOS lo mueve al menú de la aplicación con otro nombre);
    `actionDevice_settings` -> `NoRole` (hoy `TextHeuristicRole` y macOS lo confunde con Preferencias porque
    contiene "settings"); `actionAbout` conserva `AboutRole`, `actionExit` `QuitRole`.
  - La barra de herramientas pasa a `Qt::ToolButtonIconOnly` con tooltip y `accessibleName` de cada acción
    (hoy mezcla icono y texto según estilo).
- Cabecera de dispositivo (nueva, `QWidget` de 2 filas):
  - Fila 1: combo de dispositivos (el actual, se conserva `devices`, con el icono de estado por elemento) que
    se estira; a su derecha, etiqueta de batería (`QLabel`, texto plano, color secundario).
  - La batería solo aparece si el teléfono la informa; si `Device` aún no la expone, el hueco se queda
    oculto (no se inventa un valor). Formato «Batería 82 %»; si carga, «Batería 82 % (cargando)». Glifo no
    necesario, el texto basta. Por debajo del 20 % el texto usa el color normal (no rojo) y se añade «baja»:
    «Batería 15 % (baja)».
  - Fila 2: `DeviceStatusWidget` sin cambios (28 px). Se oculta solo si no hay dispositivo, como hoy.
- Búsqueda: `QLineEdit` con botón de borrar integrado (`setClearButtonEnabled(true)`), marcador de posición
  «Buscar aplicaciones», icono de lupa a la izquierda (acción con icono). Altura estándar del estilo.
  Filtra por subcadena en la etiqueta de la app, sin distinguir mayúsculas. Al escribir se ocultan los
  botones que no coinciden con `setVisible(false)`; `WrapLayout` debe ignorar los elementos ocultos
  (comprobar que `QWidgetItem::isEmpty()` los salta; si no, hacerlo en `WrapLayout`). Filtro con retraso de
  80 ms (`QTimer` de un disparo) para listas largas.
- Rejilla: sigue siendo `QScrollArea` con `WrapLayout`. Se elimina la hoja de estilos duplicada del
  `scrollAreaWidgetContents` (se deja la del `centralwidget`, que ya cubre a los hijos).
- Pie: `QStatusBar` estándar. Mensajes temporales con `showMessage(text, ms)`: 4000 ms para confirmaciones, 8000
  para errores, sin vencimiento para tareas largas (se borra con `clearMessage()`). A la derecha, un
  `QLabel` permanente: «%n aplicación(es)» o «%1 de %2 aplicaciones» si hay filtro. Se desactiva el
  `QSizeGrip` en macOS.

### 4.2 Tamaños

| Elemento | Valor |
|---|---|
| Ventana por defecto | 640 x 560 |
| Mínimo | 480 x 400 |
| Márgenes del contenido | 12 a los lados, 8 arriba y entre bloques de la cabecera |
| Celda de app | 88 de ancho x 88 de alto |
| Icono de app | 48 x 48 lógicos (hoy 56; con 48 caben 4 columnas en el mínimo y se ve más ordenado) |
| Separación entre celdas | 8 horizontal y vertical (`WrapLayout::setSpacing(8)`) |
| Etiqueta | una línea, 11 pt/fuente por defecto del sistema, elipsis a la derecha, ancho 80 |
| Combo de dispositivos | mínimo 240 de ancho |

Etiqueta con elipsis: `QToolButton` no la recorta. Se calcula el texto con
`QFontMetrics::elidedText(label, Qt::ElideRight, 80)` y se asigna con `setText`; el nombre completo vive en
el tooltip (ya se hace) y en `accessibleName`. El recorte se recalcula si cambia la fuente o el DPI (evento
`ChangeEvent` de fuente). Nada de dos líneas: mantiene la altura de celda constante.

Con 4 columnas en el mínimo: 480 - 24 de márgenes - ancho de barra de desplazamiento (~16) = 440 y
4 x 88 + 3 x 8 = 376: caben 4 con holgura; a 640 caben 6.

### 4.3 Estilo del botón de app (sustituye el actual)

El estilo actual rellena casi opaco con el color de resaltado en hover y foco, con el texto en color normal:
el texto queda ilegible en muchos temas. Nuevo estilo (hoja de estilos, solo con colores de paleta):

```
QToolButton { background: transparent; border: 2px solid transparent; border-radius: 10px; padding: 4px; }
QToolButton:hover   { background: palette(midlight); }
QToolButton:focus   { border: 2px solid palette(highlight); }
QToolButton:pressed { background: palette(highlight); color: palette(highlighted-text); }
```

- Hover: fondo suave. Foco: borde de resaltado de 2 px (visible para teclado, nunca solo color porque el borde
  es una forma). Pulsado: relleno de resaltado con texto `highlighted-text`.
- El contraste de texto sobre cualquier fondo de estas cuatro situaciones debe cumplir 4,5:1; como los
  colores son de paleta del sistema, se hereda lo que el sistema ya garantiza. En modo de alto contraste de
  Windows se deja de aplicar la hoja de estilos (`QApplication::palette()` con alto contraste) y se usa el
  estilo nativo.

### 4.4 Teclado

Atajos de la ventana:

| Atajo | Acción |
|---|---|
| Ctrl+F (Cmd+F en macOS) | enfoca el campo de búsqueda y selecciona su texto |
| Esc | con búsqueda no vacía, la borra; con la búsqueda vacía y foco en rejilla, devuelve el foco a la búsqueda; en el resto, oculta la ventana (no cierra la app) |
| Ctrl+W | oculta la ventana a la bandeja |
| Ctrl+, / Cmd+, | Ajustes (`QKeySequence::Preferences`) |
| F5 | recargar lista de dispositivos (existente, `actionReload_list`) |
| Ctrl+R / Cmd+R | actualizar lista de aplicaciones |
| Intro / Espacio | abrir la app enfocada |
| Mayús+Intro | abrir la app enfocada como pantalla del teléfono |
| Ctrl+C / Cmd+C | copiar enlace `fup://` de la app enfocada |
| Menú / Mayús+F10 | menú contextual de la app enfocada |
| Flechas | mover el foco por la rejilla |
| Inicio / Fin | primera / última app visible |
| Escribir una letra con la rejilla enfocada | pasa a la búsqueda y escribe esa letra (búsqueda al teclear) |

Foco en la rejilla (foco rodante):

- Hoy cada botón es parada de tabulador (`Qt::TabFocus`): con 80 apps son 80 Tab. Nuevo comportamiento:
  solo el botón "actual" tiene `Qt::StrongFocus`; los demás tienen `Qt::NoFocus`. Tab entra a la rejilla en
  el botón actual (el último enfocado o el primero visible) y el siguiente Tab sale de ella.
- Las flechas se manejan en un filtro de eventos del contenedor: izquierda/derecha al botón visible anterior
  o siguiente en el orden del layout; arriba/abajo al botón visible cuyo centro horizontal esté más cerca en
  la fila anterior o siguiente (comparando `geometry()`). Sin salto cíclico: en los extremos no hay efecto.
  Tras mover el foco, `QScrollArea::ensureWidgetVisible`.
- Al filtrar, si el botón actual queda oculto, el actual pasa al primero visible.

Orden de foco: barra de herramientas -> combo de dispositivos -> botón de acción de la franja de estado
(Desvincular / Emparejar) -> búsqueda -> rejilla. Los pasos del pie no reciben foco.

### 4.5 Estados vacíos

Un `QStackedWidget` bajo la búsqueda con dos páginas: 0 = rejilla, 1 = estado vacío único (`EmptyStateWidget`:
glifo de 32 px centrado, título en negrita, texto en color secundario máximo 360 px de ancho con ajuste de
línea, hasta dos botones). La cabecera sigue visible salvo en «Faltan herramientas» (donde se oculta porque no
hay forma de hablar con el teléfono; solo quedan menús y barra).

Prioridad (la primera que se cumpla):

1. Herramientas faltantes o incompatibles
2. Sin dispositivos
3. Dispositivo sin autorizar
4. Dispositivo sin conexión
5. Cargando aplicaciones (conectado, aún sin lista, menos de 15 s)
6. Sin aplicaciones (conectado, sin lista tras 15 s)
7. Sin resultados de búsqueda
8. Rejilla

```
 1. Faltan herramientas            2. Conecta tu teléfono
    (!)                               [teléfono]
    Faltan herramientas               Conecta tu teléfono
    {empty.tools.body}                {empty.nodevice.body}
    [Instalar herramientas...]        [Configurar teléfono...] [Buscar de nuevo]

 5. Cargando aplicaciones...       7. Sin resultados para «mapa»
    (barra indeterminada)             (lupa)
    {empty.loading.body}              Prueba con otro nombre.
                                      [Borrar búsqueda]
```

El estado 3 muestra el glifo Alert y el botón «Buscar de nuevo»; el 4, el glifo Alert y el texto «Reconecta el
cable o desbloquea el teléfono»; el 6, los botones «Actualizar lista» y «Configurar teléfono...».
En 5 y 6 la cabecera y la franja de emparejamiento siguen visibles. Cada estado vacío tiene
`accessibleName` igual a su título y se anuncia al aparecer (`QAccessible::updateAccessibility` con
`QAccessibleEvent::NameChanged` del contenedor).

### 4.6 Accesibilidad y HiDPI

- `accessibleName` de cada botón de app: la etiqueta completa (sin elipsis); si hay lanzador, «%1, con
  lanzador». `accessibleDescription`: «Haz clic para abrir. Menú contextual con más opciones.»
- Campo de búsqueda: `accessibleName` «Buscar aplicaciones». Botón de borrar: «Borrar búsqueda».
- Etiqueta de batería: `accessibleName` igual a su texto; la franja de estado conserva el suyo.
- Toda la información tiene doble canal (texto + forma): estados con glifo, foco con borde, lanzador con
  distintivo, batería baja con la palabra «baja».
- Contraste: texto normal y de botones 4,5:1 o más, texto grande 3:1 o más; el texto secundario sale de
  `popup_style::secondaryText(palette)` (ya calculado para claro y oscuro). Comprobar a mano en ambos modos
  con el tema por defecto de cada sistema.
- Tamaños de toque y clic: celdas de 88 x 88, botones de diálogo del estilo del sistema.
- Respetar fuentes grandes del sistema: ningún `setFixedHeight` en filas con texto, salvo la franja de estado
  (28 px) que ya existe; para esa, `setMinimumHeight` y que crezca con la fuente.
- HiDPI: `Qt::AA_EnableHighDpiScaling` y `Qt::AA_UseHighDpiPixmaps` activos en `main.cpp` (en Qt 5.15 no son
  automáticos: comprobar). Los iconos de app se piden con `QIcon::pixmap(QSize(48,48))` o se pintan con
  `devicePixelRatioF()`; los iconos del teléfono llegan en PNG de tamaño propio (cabecera `originalSize`), así
  que el distintivo de lanzador se compone sobre un pixmap de 48 x `dpr` píxeles.
- Movimiento reducido: sin animaciones propias en la ventana principal. Los popups ya respetan
  `popup_style::reducedMotion`.

## 5. Ajustes

### 5.1 Estructura

`QDialog`, 560 x 460 mínimo, `QTabWidget` con cuatro pestañas y botones Aceptar / Cancelar. Título «Ajustes»
(hoy el `.ui` trae el marcador «Dialog» y las pestañas «Main» y «Devices» sin traducir; todos los textos del
`.ui` pasan por `tr()` con id).

Cambio de comportamiento a aplicar: hoy las rutas y el modo de vídeo se guardan en cuanto se tocan y el
resto al pulsar Aceptar. Decisión: todo se guarda al Aceptar y Cancelar descarta; el diálogo mantiene los
valores en controles y los pasa a `Config` al aceptar. La advertencia de «Forzar una resolución grande» se
mantiene (con su botón por defecto Cancelar) y se muestra al elegirla, igual que hoy.

| Pestaña | Contenido | Origen |
|---|---|---|
| Herramientas | estado de las tres herramientas (`ToolsStatusWidget` compacto), «Verificar ahora», casilla de actualizaciones automáticas | nuevo (`checkUpdates`) |
| Ventanas | modo de ventana por aplicación, vídeo en ventanas, tamaño de ventana personalizado | existentes (`coherenceMode`, render, `customScreenSize`) |
| Notificaciones | estilo, posición, reducir movimiento; grupo Llamadas con «Escuchar» | existentes |
| Avanzado | rutas personalizadas de adb, scrcpy y servidor; dirección de la lista de herramientas | rutas existentes; manifiesto nuevo |

```
Herramientas                         Ventanas
+--------------------------------+   +--------------------------------+
| Herramientas de FUP            |   | [x] Una ventana por aplicación |
|  [v] adb ........ Instalado... |   |     {settings.win.coherence.tip}|
|  [v] scrcpy ..... Encontrado.. |   | Vídeo en ventanas  [Escalar v] |
|  [v] Servidor ... Instalado... |   | [ ] Tamaño de ventana personal.|
| [Verificar ahora]              |   |     Ancho [1080 px] x Alto [..]|
| [x] Buscar actualizaciones de  |   +--------------------------------+
|     las herramientas automáti- |
|     camente                    |   Notificaciones
|     Se comprueba como máximo   |   +--------------------------------+
|     una vez al día...          |   | Notificaciones                 |
+--------------------------------+   |  Estilo      [Ventana con bot.]|
                                     |  Posición    [Automática]      |
Avanzado                             |  Reducir mov.[Automático]      |
+--------------------------------+   | Llamadas                       |
| Rutas personalizadas           |   |  [ ] Escuchar (experimental)   |
|  [ ] Usar una ruta propia de   |   +--------------------------------+
|      adb                       |
|      [/ruta/adb          ][...]|
|  [ ] ... scrcpy   [ ... ][...] |
|  [ ] ... servidor [ ... ][...] |
| Lista de herramientas          |
|  Dirección [https://...      ] |
|  [Restablecer]                 |
|  (!) {settings.adv.manifest.warn}|
+--------------------------------+
```

### 5.2 Decisiones por pestaña

- Herramientas: sin acciones destructivas. «Verificar ahora» ejecuta la comprobación sobre el propio widget
  (sin abrir otro diálogo). La casilla de actualizaciones automáticas guarda `checkUpdates` (por defecto
  activada). Debajo, en gris: «Se comprueba como máximo una vez al día al abrir FUP.».
- Ventanas: «Modo de coherencia» pasa a llamarse «Una ventana por aplicación» (el nombre técnico queda en el
  tooltip). El combo de vídeo conserva sus ids `device.render.*`. El tamaño personalizado deja de estar
  dentro de un grupo oculto: casilla + dos `QSpinBox` en una fila.
- Notificaciones: se conservan los ids `ui.style.*`, `ui.corner.*`, `ui.motion.*` y `call.listen*`. Los
  grupos se rotulan con `QGroupBox`.
- Avanzado: cada ruta es una fila: casilla «Usar una ruta propia de adb», campo y botón «Elegir...» (hoy
  «...»). Campo y botón se desactivan si la casilla está apagada. El campo del manifiesto lleva como marcador
  de posición la dirección por defecto y «Restablecer» borra el valor. Aviso fijo (glifo Alert) sobre
  seguridad: una lista propia puede apuntar a herramientas que FUP no ha verificado, porque la firma SHA-256
  esperada sale de la propia lista.
- No se crean ajustes más allá de `checkUpdates` y la dirección de la lista de herramientas.

## 6. Orden de implementación y checklist de textos

### 6.1 Orden recomendado

1. `ToolsStatusWidget` con su máquina de estados (sin red real: probar con estados simulados) y los glifos
   `Check` y `Link` en `popup_style`.
2. Diálogo «Herramientas de FUP» y entradas de menú de bandeja y Ayuda (permiten probar el widget de verdad).
3. `OnboardingDialog` (páginas Bienvenida, Herramientas, Listo; luego Teléfono).
4. Ajustes reordenados en cuatro pestañas, todo por `tr()`, guardado al aceptar, pestaña Herramientas y
   Avanzado.
5. Menús contextuales de botón y de fondo, distintivo de lanzador, mensajes del pie.
6. Rediseño de la ventana principal: cabecera, búsqueda, estilo del botón, tamaños, foco rodante,
   `EmptyStateWidget`, roles de menú de macOS.
7. Textos: pasar los literales de la bandeja a `tr()`; diego genera `fup_es.ts` y `fup_en_US.ts` desde la
   tabla de 6.2.
8. Verificación manual en claro y oscuro, HiDPI y con teclado (elena).

### 6.2 Tabla de cadenas nuevas (`tr("English", "id")`)

Los ids ya existentes que se conservan sin cambios (`ui.style.*`, `ui.corner.*`, `ui.motion.*`,
`device.render.*`, `call.*`, `pair.*`, `ui.show_notifications`, `ui.popups.pause`) no se repiten aquí.
«Numerus» indica plural de Qt con `%n`.

| id | Español | English (texto fuente) |
|---|---|---|
| wiz.title | Configurar FUP | Set up FUP |
| wiz.step.n | Paso %1 de %2 | Step %1 of %2 |
| wiz.btn.back | Atrás | Back |
| wiz.btn.next | Siguiente | Next |
| wiz.btn.cancel | Ahora no | Not now |
| wiz.btn.finish | Empezar | Start |
| wiz.cancel.title | ¿Salir de la configuración? | Leave setup? |
| wiz.cancel.body | Puedes volver a abrirla cuando quieras desde Ayuda > Verificar herramientas... o Ayuda > Configurar teléfono.... | You can open it again at any time from Help > Check tools... or Help > Set up phone.... |
| wiz.cancel.leave | Salir | Leave |
| wiz.cancel.stay | Seguir configurando | Keep setting up |
| wiz.welcome.title | Bienvenido a FUP | Welcome to FUP |
| wiz.welcome.subtitle | Tu teléfono Android, junto a tu escritorio. | Your Android phone, next to your desktop. |
| wiz.welcome.body | FUP muestra las notificaciones y las llamadas de tu teléfono en este equipo y abre sus aplicaciones en ventanas propias. Para eso necesita tres herramientas y la app FUP en el teléfono. Te guiamos en tres pasos; tarda unos minutos. | FUP shows your phone's notifications and calls on this computer and opens its apps in their own windows. It needs three tools and the FUP app on the phone. We guide you in three steps; it takes a few minutes. |
| wiz.welcome.step1 | Herramientas: descarga adb y scrcpy | Tools: download adb and scrcpy |
| wiz.welcome.step2 | Teléfono: activa la depuración y conecta | Phone: turn on debugging and connect |
| wiz.welcome.step3 | Listo: empieza a usar FUP | Done: start using FUP |
| wiz.welcome.note | Todo se descarga de los servidores de FUP y se comprueba con una firma antes de instalarse. | Everything is downloaded from FUP's servers and checked against a checksum before it is installed. |
| wiz.tools.title | Herramientas | Tools |
| wiz.tools.subtitle | FUP usa adb, scrcpy y el servidor de scrcpy. Puede descargarlas por ti. | FUP uses adb, scrcpy and the scrcpy server. It can download them for you. |
| tool.adb.name | adb (puente con el teléfono) | adb (bridge to the phone) |
| tool.scrcpy.name | scrcpy (cliente de pantalla) | scrcpy (screen client) |
| tool.server.name | Servidor de scrcpy | scrcpy server |
| tool.state.checking | Comprobando... | Checking... |
| tool.state.notfound | No encontrado | Not found |
| tool.state.system | Encontrado en el sistema · versión %1 | Found on this system · version %1 |
| tool.state.installed | Instalado por FUP · versión %1 | Installed by FUP · version %1 |
| tool.state.downloading | Descargando... %1 de %2 | Downloading... %1 of %2 |
| tool.state.verifying | Comprobando la firma... | Verifying checksum... |
| tool.state.installing | Instalando... | Installing... |
| tool.state.mismatch | Versión incompatible: tienes la %1 y FUP necesita la %2 | Incompatible version: you have %1 and FUP needs %2 |
| tool.state.error | No se pudo instalar | Could not install |
| tool.size.mb | %1 MB | %1 MB |
| tool.btn.download | Descargar | Download |
| tool.btn.cancel | Cancelar | Cancel |
| tool.btn.retry | Reintentar | Retry |
| tool.btn.fix | Descargar la versión correcta | Download the right version |
| tool.btn.reinstall | Reinstalar | Reinstall |
| tool.btn.use_fup | Usar la versión de FUP | Use FUP's version |
| tool.btn.details | Detalles | Details |
| tool.btn.all | Descargar todo | Download all |
| tool.btn.all.cancel | Cancelar descargas | Cancel downloads |
| tool.btn.recheck | Buscar de nuevo | Check again |
| tool.summary | %1 de %2 herramientas listas | %1 of %2 tools ready |
| tool.progress.name | Progreso de la descarga de %1 | Download progress for %1 |
| tool.offline.title | Sin conexión a internet | No internet connection |
| tool.offline.body | No se pudo contactar con el servidor de descargas. Conéctate a internet y pulsa Reintentar. Si ya tienes adb y scrcpy en otra carpeta, indica su ruta en Ajustes > Avanzado. | Could not reach the download server. Connect to the internet and press Retry. If you already have adb and scrcpy in another folder, set their path in Settings > Advanced. |
| tool.offline.settings | Abrir Ajustes | Open Settings |
| tool.err.network | No se pudo descargar %1. Comprueba tu conexión a internet e inténtalo de nuevo. | Could not download %1. Check your internet connection and try again. |
| tool.err.http | El servidor de descargas respondió con un error (%1). Inténtalo de nuevo más tarde. | The download server answered with an error (%1). Try again later. |
| tool.err.hash | El archivo descargado de %1 no coincide con la firma esperada y se descartó. No se instaló nada. Inténtalo de nuevo; si se repite, actualiza FUP. | The file downloaded for %1 does not match the expected checksum and was discarded. Nothing was installed. Try again; if it happens again, update FUP. |
| tool.err.disk | No se pudo guardar %1: no hay espacio suficiente o la carpeta no permite escribir (%2). Libera espacio o revisa los permisos. | Could not save %1: there is not enough space or the folder is not writable (%2). Free some space or check the permissions. |
| tool.err.extract | No se pudo extraer %1. El archivo puede estar dañado; inténtalo de nuevo. | Could not unpack %1. The file may be damaged; try again. |
| tool.err.platform | No hay una versión de %1 para este sistema. Instálalo por tu cuenta e indica su ruta en Ajustes > Avanzado. | There is no build of %1 for this system. Install it yourself and set its path in Settings > Advanced. |
| tool.err.manifest | No se pudo leer la lista de herramientas de FUP. Reinstala FUP o revisa la dirección de la lista en Ajustes > Avanzado. | Could not read FUP's tools list. Reinstall FUP or check the list address in Settings > Advanced. |
| tool.err.busy | No se puede actualizar %1 mientras haya ventanas del teléfono abiertas. Ciérralas e inténtalo de nuevo. | %1 cannot be updated while phone windows are open. Close them and try again. |
| tool.err.pair_kept | Scrcpy y su servidor se actualizan juntos, así que no se instaló ninguno de los dos. | scrcpy and its server are updated together, so neither was installed. |
| tool.err.kept | Se mantiene la versión anterior. | The previous version is kept. |
| wiz.phone.title | Teléfono | Phone |
| wiz.phone.subtitle | Prepara tu teléfono Android y conéctalo con un cable USB. | Get your Android phone ready and connect it with a USB cable. |
| wiz.phone.s1.title | Activa las Opciones de desarrollador | Turn on Developer options |
| wiz.phone.s1.body | En el teléfono abre Ajustes > Acerca del teléfono y toca siete veces «Número de compilación». En algunos teléfonos está en «Información del software». | On the phone open Settings > About phone and tap «Build number» seven times. On some phones it is under «Software information». |
| wiz.phone.s2.title | Activa la depuración por USB | Turn on USB debugging |
| wiz.phone.s2.body | Entra en Ajustes > Sistema > Opciones de desarrollador y activa «Depuración por USB». | Go to Settings > System > Developer options and turn on «USB debugging». |
| wiz.phone.s3.title | Conecta el cable y autoriza este equipo | Connect the cable and allow this computer |
| wiz.phone.s3.body | Cuando el teléfono pregunte «¿Permitir la depuración por USB?», marca «Permitir siempre desde este equipo» y toca Permitir. | When the phone asks «Allow USB debugging?», check «Always allow from this computer» and tap Allow. |
| wiz.phone.prompt.title | El teléfono no muestra el aviso | The phone does not show the prompt |
| wiz.phone.prompt.body | Desbloquea la pantalla, desconecta y vuelve a conectar el cable y comprueba que el modo USB sea «Transferencia de archivos». Si sigue sin salir, en Opciones de desarrollador toca «Revocar autorizaciones de depuración USB» y vuelve a conectar. | Unlock the screen, unplug and plug the cable again and check that the USB mode is «File transfer». If it still does not appear, in Developer options tap «Revoke USB debugging authorizations» and reconnect. |
| wiz.phone.s4.title | Instala la app FUP | Install the FUP app |
| wiz.phone.s4.body | FUP necesita su app en el teléfono para enviar notificaciones y llamadas. | FUP needs its app on the phone to send notifications and calls. |
| wiz.phone.s5.title | Concede los permisos | Grant the permissions |
| wiz.phone.s5.body | Acceso a notificaciones y, si quieres ver las llamadas, los permisos de llamadas. Después empareja el teléfono. | Notification access and, if you want to see calls, the call permissions. Then pair the phone. |
| wiz.phone.xiaomi.title | ¿Tienes un Xiaomi, Redmi o POCO? | Do you have a Xiaomi, Redmi or POCO? |
| wiz.phone.xiaomi.body | Además activa «Instalar vía USB» y «Depuración por USB (ajustes de seguridad)» en Opciones de desarrollador. Estos teléfonos pueden pedirte que inicies sesión con una cuenta Xiaomi para activarlas. | Also turn on «Install via USB» and «USB debugging (Security settings)» in Developer options. These phones may ask you to sign in with a Xiaomi account to enable them. |
| wiz.phone.devices | Teléfonos detectados | Detected phones |
| wiz.phone.devices.empty | No se detecta ningún teléfono. Conéctalo con el cable USB y desbloquea la pantalla. | No phone detected. Connect it with the USB cable and unlock the screen. |
| wiz.phone.choose | Elige un teléfono de la lista | Choose a phone from the list |
| wiz.phone.dev.ready | Listo | Ready |
| wiz.phone.dev.unauthorized | Esperando que autorices la depuración en el teléfono | Waiting for you to allow debugging on the phone |
| wiz.phone.dev.offline | Sin conexión; reconecta el cable | Offline; reconnect the cable |
| wiz.phone.dev.noperm | Sin permiso para usar el USB; revisa las reglas udev | No permission to use USB; check the udev rules |
| wiz.phone.check.detected | Teléfono detectado | Phone detected |
| wiz.phone.check.authorized | Depuración USB autorizada | USB debugging allowed |
| wiz.phone.check.app | App FUP instalada | FUP app installed |
| wiz.phone.check.notif | Acceso a notificaciones concedido | Notification access granted |
| wiz.phone.check.paired | Teléfono emparejado | Phone paired |
| wiz.phone.btn.install | Instalar app FUP | Install FUP app |
| wiz.phone.installing | Instalando en el teléfono... | Installing on the phone... |
| wiz.phone.install.fail | No se pudo instalar la app en el teléfono (%1). En Xiaomi activa «Instalar vía USB»; en otros teléfonos acepta el aviso que aparece en la pantalla. | Could not install the app on the phone (%1). On Xiaomi turn on «Install via USB»; on other phones accept the prompt shown on the screen. |
| wiz.phone.noapk | No se encontró el archivo de la app FUP en esta instalación. | The FUP app file was not found in this installation. |
| wiz.phone.btn.notif | Abrir acceso a notificaciones | Open notification access |
| wiz.phone.btn.calls | Permisos de llamadas... | Call permissions... |
| wiz.phone.btn.pair | Emparejar | Pair |
| wiz.phone.btn.skip | Omitir este paso | Skip this step |
| wiz.phone.locked.tip | Primero completa el paso anterior | Complete the previous step first |
| wiz.done.title | Todo listo | All set |
| wiz.done.subtitle | FUP ya puede mostrar tu teléfono. | FUP can now show your phone. |
| wiz.done.tools | Herramientas listas | Tools ready |
| wiz.done.phone | Teléfono preparado | Phone ready |
| wiz.done.paired | App FUP emparejada | FUP app paired |
| wiz.done.pending.tag | pendiente | pending |
| wiz.done.pending | Faltan algunos pasos. Puedes completarlos más tarde desde el menú Ayuda. | Some steps are missing. You can finish them later from the Help menu. |
| wiz.done.body | FUP queda en %1. Desde ahí puedes mostrar el lanzador de aplicaciones, ver el estado del teléfono y cambiar los ajustes. | FUP stays in %1. From there you can show the app launcher, see the phone's status and change the settings. |
| wiz.done.place.mac | la barra de menús | the menu bar |
| wiz.done.place.win | el área de notificaciones | the notification area |
| wiz.done.place.linux | la bandeja del sistema | the system tray |
| wiz.done.hint | Haz clic en una aplicación para abrirla en su propia ventana. Con clic derecho puedes crear un lanzador nativo. | Click an app to open it in its own window. Right-click it to create a native launcher. |
| tools.dialog.title | Herramientas de FUP | FUP tools |
| tools.dialog.subtitle | Estado de adb, scrcpy y el servidor de scrcpy. | Status of adb, scrcpy and the scrcpy server. |
| tools.btn.check | Verificar ahora | Check now |
| tools.btn.close | Cerrar | Close |
| tools.menu.check | Verificar herramientas... | Check tools... |
| tools.menu.update | Actualización de herramientas disponible... | Tools update available... |
| tools.menu.setup_phone | Configurar teléfono... | Set up phone... |
| tools.checking | Comprobando herramientas... | Checking tools... |
| tools.uptodate | Las herramientas están al día. | The tools are up to date. |
| tools.update.tray.title | Actualización de herramientas | Tools update |
| tools.update.tray | Hay una versión nueva de las herramientas de FUP. Haz clic para actualizar. | There is a new version of FUP's tools. Click to update. |
| tools.update.title | Actualización de herramientas disponible | Tools update available |
| tools.update.body | Hay versiones nuevas de las herramientas de FUP: | There are new versions of FUP's tools: |
| tools.update.line | %1: %2 → %3 | %1: %2 → %3 |
| tools.update.size | Descarga total: %1 MB. Se instalan en la carpeta de FUP; tus herramientas del sistema no se tocan. | Total download: %1 MB. They are installed in FUP's folder; your system tools are not touched. |
| tools.update.windows | Hay %n ventana(s) del teléfono abierta(s). Se cerrarán para actualizar. (numerus) | %n phone window(s) open. They will be closed to update. (numerus) |
| tools.update.now | Actualizar ahora | Update now |
| tools.update.close_and_update | Cerrar ventanas y actualizar | Close windows and update |
| tools.update.later | Más tarde | Later |
| tools.update.done | Herramientas actualizadas. | Tools updated. |
| tools.update.fail | No se pudo completar la actualización. | The update could not be completed. |
| tools.update.required.title | Hace falta actualizar las herramientas | The tools need an update |
| tools.update.required.body | La versión instalada de %1 no es compatible con el resto. FUP no puede abrir ventanas del teléfono hasta que la actualices. | The installed version of %1 is not compatible with the rest. FUP cannot open phone windows until you update it. |
| menu.app.open | Abrir | Open |
| menu.app.open_phone | Abrir como pantalla del teléfono | Open as phone screen |
| menu.app.add_launcher | Agregar lanzador | Add launcher |
| menu.app.remove_launcher | Quitar lanzador | Remove launcher |
| menu.app.copy_link | Copiar enlace fup:// | Copy fup:// link |
| menu.app.offline.tip | Conecta el teléfono para abrir esta app | Connect the phone to open this app |
| menu.grid.add_all | Agregar todos los lanzadores | Add all launchers |
| menu.grid.remove_all | Quitar todos los lanzadores | Remove all launchers |
| menu.grid.refresh | Actualizar lista de aplicaciones | Refresh app list |
| menu.grid.all_have.tip | Todas las apps ya tienen lanzador | All apps already have a launcher |
| menu.grid.none_have.tip | Ninguna app tiene lanzador | No app has a launcher |
| ui.app.has_launcher | Tiene lanzador | Has a launcher |
| ui.app.with_launcher | %1, con lanzador | %1, with launcher |
| ui.app.hint | Haz clic para abrir. El menú contextual tiene más opciones. | Click to open. The context menu has more options. |
| msg.opening_phone | Abriendo %1 en la pantalla del teléfono... | Opening %1 on the phone screen... |
| msg.launcher.added | Lanzador creado: %1 | Launcher created: %1 |
| msg.launcher.removed | Lanzador quitado: %1 | Launcher removed: %1 |
| msg.launcher.fail | No se pudo crear o quitar el lanzador de %1: %2 | Could not create or remove the launcher for %1: %2 |
| msg.launcher.progress | Creando lanzadores... %1 de %2 | Creating launchers... %1 of %2 |
| msg.launcher.all_added | %n lanzador(es) creado(s) (numerus) | %n launcher(s) created (numerus) |
| msg.launcher.partial | Se crearon %1 de %2 lanzadores; %3 fallaron | %1 of %2 launchers were created; %3 failed |
| msg.launcher.all_removed | %n lanzador(es) quitado(s) (numerus) | %n launcher(s) removed (numerus) |
| msg.link.copied | Enlace copiado | Link copied |
| msg.apps.refreshing | Actualizando lista de aplicaciones... | Refreshing app list... |
| msg.apps.refreshed | Lista actualizada: %n aplicación(es) (numerus) | List refreshed: %n app(s) (numerus) |
| dlg.add_all.title | Agregar todos los lanzadores | Add all launchers |
| dlg.add_all.body | Se crearán %n lanzador(es) en %1. Puedes quitarlos cuando quieras. (numerus) | %n launcher(s) will be created in %1. You can remove them at any time. (numerus) |
| dlg.add_all.filtered | Solo se incluyen las aplicaciones de la búsqueda actual. | Only the apps in the current search are included. |
| dlg.add_all.confirm | Agregar | Add |
| dlg.remove_all.title | Quitar todos los lanzadores | Remove all launchers |
| dlg.remove_all.body | Se quitarán %n lanzador(es) de FUP de este teléfono. Las aplicaciones del teléfono no se tocan. (numerus) | %n FUP launcher(s) for this phone will be removed. The phone's apps are not touched. (numerus) |
| dlg.remove_all.confirm | Quitar | Remove |
| menu.launcher.place.mac | la carpeta Aplicaciones/FUP | the Applications/FUP folder |
| menu.launcher.place.win | la carpeta FUP del menú Inicio | the FUP folder in the Start menu |
| menu.launcher.place.linux | el menú de aplicaciones | the applications menu |
| tray.reconnect | Reconectar | Reconnect |
| tray.show | Mostrar lanzador | Show launcher |
| tray.settings | Ajustes... | Settings... |
| tray.quit | Salir | Quit |
| tray.no_device | Sin teléfono conectado | No phone connected |
| main.search.placeholder | Buscar aplicaciones | Search apps |
| main.search.clear | Borrar búsqueda | Clear search |
| main.battery | Batería %1 % | Battery %1% |
| main.battery.charging | Batería %1 % (cargando) | Battery %1% (charging) |
| main.battery.low | Batería %1 % (baja) | Battery %1% (low) |
| main.status.apps | %n aplicación(es) (numerus) | %n app(s) (numerus) |
| main.status.filtered | %1 de %2 aplicaciones | %1 of %2 apps |
| empty.tools.title | Faltan herramientas | Tools are missing |
| empty.tools.body | FUP necesita adb y scrcpy para hablar con el teléfono y abrir sus aplicaciones. | FUP needs adb and scrcpy to talk to the phone and open its apps. |
| empty.tools.btn | Instalar herramientas... | Install tools... |
| empty.tools.fix.title | Hay que actualizar las herramientas | The tools need an update |
| empty.tools.fix.body | Una de las herramientas no es compatible con las demás. Actualízala para volver a abrir aplicaciones. | One of the tools is not compatible with the others. Update it to open apps again. |
| empty.nodevice.title | Conecta tu teléfono | Connect your phone |
| empty.nodevice.body | Conéctalo con un cable USB, desbloquea la pantalla y acepta la depuración por USB. Si es la primera vez, la guía te lo explica paso a paso. | Connect it with a USB cable, unlock the screen and accept USB debugging. If this is your first time, the guide explains it step by step. |
| empty.btn.setup_phone | Configurar teléfono... | Set up phone... |
| empty.btn.rescan | Buscar de nuevo | Check again |
| empty.unauth.title | Autoriza este equipo en el teléfono | Allow this computer on the phone |
| empty.unauth.body | Mira la pantalla del teléfono y acepta «¿Permitir la depuración por USB?». | Look at the phone screen and accept «Allow USB debugging?». |
| empty.offline.title | Teléfono sin conexión | Phone offline |
| empty.offline.body | Reconecta el cable o desbloquea el teléfono. | Reconnect the cable or unlock the phone. |
| empty.loading.title | Cargando aplicaciones... | Loading apps... |
| empty.loading.body | Un momento, el teléfono está enviando su lista. | One moment, the phone is sending its list. |
| empty.noapps.title | Sin aplicaciones todavía | No apps yet |
| empty.noapps.body | El teléfono no ha enviado su lista. Comprueba que la app FUP esté instalada y emparejada. | The phone has not sent its list. Check that the FUP app is installed and paired. |
| empty.btn.refresh | Actualizar lista | Refresh list |
| empty.search.title | Sin resultados para «%1» | No results for «%1» |
| empty.search.body | Prueba con otro nombre. | Try another name. |
| empty.search.btn | Borrar búsqueda | Clear search |
| settings.tab.tools | Herramientas | Tools |
| settings.tab.windows | Ventanas | Windows |
| settings.tab.notifications | Notificaciones | Notifications |
| settings.tab.advanced | Avanzado | Advanced |
| settings.tools.group | Herramientas de FUP | FUP tools |
| settings.tools.auto | Buscar actualizaciones de las herramientas automáticamente | Check for tools updates automatically |
| settings.tools.auto.hint | Se comprueba como máximo una vez al día al abrir FUP. | Checked at most once a day when FUP opens. |
| settings.win.coherence | Una ventana por aplicación | One window per app |
| settings.win.coherence.tip | Cada aplicación se abre en su propia ventana, como una app del equipo (modo coherencia). Desactívalo para ver la pantalla principal del teléfono. | Each app opens in its own window, like a computer app (coherence mode). Turn it off to see the phone's main screen. |
| settings.win.custom_size | Tamaño de ventana personalizado | Custom window size |
| settings.win.width | Ancho | Width |
| settings.win.height | Alto | Height |
| settings.notif.group | Notificaciones | Notifications |
| settings.calls.group | Llamadas | Calls |
| settings.adv.paths.group | Rutas personalizadas | Custom paths |
| settings.adv.use_adb | Usar una ruta propia de adb | Use my own adb path |
| settings.adv.use_scrcpy | Usar una ruta propia de scrcpy | Use my own scrcpy path |
| settings.adv.use_server | Usar una ruta propia del servidor de scrcpy | Use my own scrcpy server path |
| settings.adv.choose | Elegir... | Choose... |
| settings.adv.manifest.group | Lista de herramientas | Tools list |
| settings.adv.manifest.label | Dirección | Address |
| settings.adv.manifest.reset | Restablecer | Reset |
| settings.adv.manifest.warn | Cambia esto solo si sabes de dónde vienen las herramientas. FUP comprueba la firma de lo que descarga, pero la firma esperada la indica esta lista. | Change this only if you know where the tools come from. FUP checks the checksum of what it downloads, but the expected checksum comes from this list. |
| settings.apply.note | Los cambios se guardan al pulsar Aceptar. | Changes are saved when you press OK. |

Las cadenas de las secciones 7 y 8 están en la tabla de 9.3.

## 7. Inicio por dispositivo (lanzador de apps tipo Launchpad)

### 7.1 Qué es y cómo se relaciona con la ventana principal

«Inicio» es una ventana propia y ligera que muestra las apps de UN dispositivo, para abrir una app en dos
gestos desde el Dock, la barra de tareas o la bandeja. No es la ventana principal y no reutiliza su
composición (cabecera, franja de estado, barra de herramientas, `QToolButton` en `WrapLayout`). Lo único
que comparte con ella es la lógica: el mismo modelo de apps, el mismo menú contextual (3.1 y 3.2) y el mismo
lanzamiento (`launchApp`). El usuario elige la presentación por dispositivo entre varios estilos (7.5); el
estilo cambia la forma de la ventana, no lo que hace.

### 7.2 Modelo común y armazón de la ventana

Un único modelo alimenta a todos los estilos, para que cambiar de estilo sea instantáneo y no pierda la
búsqueda ni la selección:

| Clase | Qué es |
|---|---|
| `HomeModel : QAbstractListModel` | Las apps del dispositivo (las mismas que reciben `addLauncherSlot` y la caché de iconos), más la lista de fijadas y las recientes. Roles: `DisplayRole` (etiqueta, texto plano), `DecorationRole` (icono), `PkgRole`, `ActivityRole`, `HasLauncherRole`, `PinnedRole`, `RecentRankRole`. Una instancia por dispositivo, compartida entre ventana principal e Inicio |
| `HomeProxy : QSortFilterProxyModel` | Filtro por subcadena sin distinguir mayúsculas ni tildes (se normaliza a NFD y se quitan marcas combinadas) y orden: alfabético con `QCollator` (local, modo numérico) o recientes primero. Opciones `onlyPinned` y `onlyRecent` para las secciones |
| `LetterHeaderModel : QAbstractListModel` | Envuelve a `HomeProxy` e intercala filas de cabecera de letra («A», «B», «#» para lo que no empieza por letra). Las cabeceras no son seleccionables ni habilitadas. Solo lo usan los estilos con listado alfabético |
| `AppDelegate : QStyledItemDelegate` | Pinta icono, etiqueta con elipsis (`QFontMetrics::elidedText`), distintivo de lanzador (3.1) y estado de hover, selección y foco con la paleta (`QStyle::State_*`, nunca colores fijos). Es lo que sustituye a los `QToolButton` |
| `AppMenuBuilder` | Construye los menús 3.1 y 3.2; lo usan la ventana principal e Inicio |

Un estilo es un `QWidget` que recibe el modelo y emite dos señales: `openRequested(index, asPhoneScreen)` y
`menuRequested(index, globalPos)`. Fábrica `createHomeStyle(styleId, model, parent)`. El armazón,
`HomeWindow : QWidget`, no sabe nada del dibujo de cada estilo:

- Una instancia por dispositivo (si existe, se enfoca). Nivel superior `Qt::Tool | Qt::FramelessWindowHint`,
  fondo redondeado pintado con `QPalette::Window` y borde de 1 px con `popup_style::cardBorder`; el radio lo
  fija el estilo. Opaca: sin desenfoque (Qt Widgets no lo ofrece de forma portable y no se añade código
  nativo). No es `WindowStaysOnTop`.
- Posición: cada estilo declara su colocación (7.5). Con «Recordar la posición donde lo dejo» activo, el
  panel se arrastra desde su cabecera o cualquier fondo libre y la próxima vez abre donde se dejó; si la
  pantalla guardada ya no existe, vuelve a la colocación del estilo. Desactivado (valor por defecto), siempre
  abre en la colocación del estilo y no se arrastra.
- Se cierra con Esc, con Ctrl+W / Cmd+W, al perder el foco (`WindowDeactivate`, salvo mientras haya un menú
  contextual o un diálogo abierto desde Inicio, y salvo con «Recordar la posición» activo, donde solo cierran
  Esc y el botón cerrar) y, si «Cerrar Inicio al abrir una app» está activo (por defecto sí), al abrir una app.
- Abrir una app es exactamente lo mismo que el botón de la ventana principal: `launchApp(device, pkg,
  label)`; además se apunta la app como reciente (máximo 10).
- Cambio rápido de estilo: un `QToolButton` con menú (icono de rejilla, tooltip «Cambiar estilo de Inicio»,
  `accessibleName` igual) en la cabecera de cada estilo, con tres opciones exclusivas marcadas (Cuadrícula
  grande, Menú compacto, Lista), un separador y «Más ajustes...» (abre el Centro de control en este
  dispositivo). Elegir un estilo recrea el contenido con el mismo modelo, conserva el texto de búsqueda,
  guarda `launchpadStyle` y recoloca la ventana según el estilo nuevo.
- Estados (7.3), menú contextual y teclado (4.4) son comunes; cada estilo añade lo suyo.
- Pie común y botón «Centro de control»: solo en Cuadrícula grande; los otros estilos no tienen pie
  (el ajuste está en «Más ajustes...»).

Los avisos de las acciones del menú contextual (lanzador creado, enlace copiado) salen como etiqueta
temporal de 3 s en el lugar del contador de apps (Cuadrícula grande) o como globo de la bandeja
(`QSystemTrayIcon::showMessage`) en los demás.

### 7.3 Estados

| Estado | Qué se muestra |
|---|---|
| Cargando | `EmptyStateWidget` «Cargando aplicaciones...» con barra indeterminada (igual que 4.5, estado 5) |
| Sin aplicaciones tras 15 s | «Sin aplicaciones todavía» con «Actualizar lista» (igual que 4.5, estado 6) |
| Sin resultados de búsqueda | «Sin resultados para «%1»» con «Borrar búsqueda» |
| Dispositivo sin conexión, hay lista guardada | Recuadro informativo arriba («%1 está sin conexión», «Mostrando la última lista guardada.», botón «Reconectar») y la rejilla desactivada (`setEnabled(false)`, atenuada por la paleta); los botones no abren nada. En cuanto vuelve la conexión el recuadro desaparece y la rejilla se activa sin cerrar la ventana |
| Dispositivo sin conexión, sin lista | Estado vacío «Teléfono sin conexión» (`empty.offline.*`) con «Reconectar» |
| Herramientas faltantes | Estado vacío «Faltan herramientas» (`empty.tools.*`) con «Instalar herramientas...»; el botón cierra Inicio y abre el asistente |
| Dispositivo desconocido (por ejemplo, olvidado) | «Dispositivo no encontrado» con «Abrir Centro de control»; sin rejilla |

«Reconectar» llama a la misma acción que el menú de bandeja y muestra «Reconectando con %1...» en el pie.
La lista guardada es la de iconos y etiquetas que ya persisten en la caché del dispositivo; Inicio nunca
bloquea la interfaz esperando al teléfono.

### 7.4 Lanzador nativo de Inicio por dispositivo

- Un lanzador por dispositivo, con nombre «Apps de <nombre del dispositivo>» (`home.title`), icono igual al del
  dispositivo y destino `fup://home?device=<id>`. Se crea y se quita desde el Centro de control (8.4); no hay
  otro lugar, para que no haya dos caminos.
- `Application::parseLaunchUrl` hoy solo acepta el host `launch` con `device` y `pkg`; se añade el host
  `home` con `device` obligatorio, mismas reglas (máximo 256 caracteres, id validado como los demás ids de
  dispositivo). `Application::handleLaunchMessage` ya admite cualquier URL `fup://`. Señal nueva
  `homeRequested(deviceId)`.
- Si FUP no está abierto, el lanzador lo arranca y después abre Inicio (mismo camino que los lanzadores de
  apps). Si el dispositivo no está conectado, Inicio abre en estado sin conexión y se lanza un intento de
  reconexión.
- Si el nombre o el icono del dispositivo cambian y existe el lanzador, se reescribe (nombre e icono). El
  Centro de control lo avisa (8.5).
- macOS: botón «Anclar al Dock» junto a «Quitar lanzador de Inicio» (8.4), habilitado cuando el lanzador
  existe (si no existe, lo crea primero). Pide confirmación porque edita las preferencias del Dock
  (`com.apple.dock`, lista `persistent-apps`) y reinicia el Dock un instante. Si ya está anclado, el botón pasa
  a «Quitar del Dock». Fallo: mensaje con la alternativa de arrastrar el lanzador.
- Windows y Linux: no se ancla por programa (no hay forma estable ni verificada). El botón es «Mostrar
  lanzador» (abre la carpeta que contiene el lanzador en el explorador de archivos) y debajo hay una línea
  gris con la instrucción para arrastrarlo a la barra de tareas o al panel.
- Si hay dos o más dispositivos conocidos, los lanzadores de apps individuales se nombran «App (nombre del
  dispositivo)» para que no choquen; con un solo dispositivo se quedan como hoy («App»).

### 7.5 Estilos de presentación

Se entregan primero tres: Cuadrícula grande, Menú compacto y Lista. «Búsqueda primero» queda especificado
y reservado (el valor `search` existe en el ajuste, pero no aparece en los menús hasta que se implemente).

Valor por defecto por sistema (solo cuando el dispositivo no tiene `launchpadStyle` guardado; no se escribe
hasta que el usuario lo cambia):

| Sistema | Estilo | Motivo |
|---|---|---|
| macOS | Cuadrícula grande | es lo que se espera del Launchpad |
| Windows | Menú compacto | es lo que se espera del menú Inicio |
| Linux | Lista | los escritorios de Linux son muy distintos y no todos tienen compositor; una lista estrecha es el estilo que se comporta bien en todos |

#### 7.5.1 Cuadrícula grande

Panel grande centrado, no pantalla completa real (la pantalla completa exacta depende del sistema y se rompe
con barras de menús y Dock; el panel grande funciona igual en los tres).

```
+------------------------------------------------------------------------+
|  [ico] Apps de Pixel 7                      [Q Buscar aplicaciones (x)]  [rejilla v] [x] |
|------------------------------------------------------------------------|
|                                                                        |
|     +------+     +------+     +------+     +------+     +------+       |
|     |      |     |      |     |      |     |      |     |      |       |
|     | 96px |     | 96px |     | 96px |     | 96px |     | 96px |       |
|     +------+     +------+     +------+     +------+     +------+       |
|     Chat         Cámara       Mapas        Música       Notas...       |
|     ...                                                                |
|------------------------------------------------------------------------|
|  42 aplicaciones                                  [Centro de control]  |
+------------------------------------------------------------------------+
```

- Tamaño: 80 % del área disponible de la pantalla donde está el puntero, con máximo 1100 x 760 y mínimo
  640 x 480; centrada. Radio 18. Sin redimensionar.
- Cabecera de una fila: icono y título «Apps de %1» a la izquierda; búsqueda centrada de 320 de ancho (recibe el
  foco al abrir); a la derecha el botón de estilo y la X.
- Iconos: 96 lógicos por defecto, deslizador de 64 a 128 en pasos de 16. Celda = icono + 32 de ancho y icono
  + 44 de alto (etiqueta de una línea con elipsis; sin etiqueta, icono + 16 de alto). Orden alfabético o
  recientes; las fijadas no tienen sección aparte (el orden de fijadas es solo para Menú y Lista).
- Desplazamiento vertical continuo y fino (`ScrollPerPixel`); no hay paginación ni puntos de página.
- Se cierra con Esc, clic fuera (pérdida del foco) y, por defecto, al abrir una app.
- Widgets: `QListView` con `setViewMode(IconMode)`, `setResizeMode(Adjust)`, `setMovement(Static)`,
  `setUniformItemSizes(true)`, `setIconSize`, `setGridSize`, `setWordWrap(false)`,
  `setFrameShape(NoFrame)`, `setSpacing(8)`, `setHorizontalScrollBarPolicy(ScrollBarAlwaysOff)`,
  `setVerticalScrollMode(ScrollPerPixel)`, `setContextMenuPolicy(CustomContextMenu)`, `setMouseTracking(true)`,
  modelo `HomeProxy`, delegado `AppDelegate`. Cabecera con `QHBoxLayout`, `QLineEdit` con botón de borrar y
  `QToolButton` con `QMenu`.

#### 7.5.2 Menú compacto

Panel anclado, a la manera del menú Inicio de Windows: fijadas arriba, todas las apps abajo con letras.

```
+--------------------------------------------+
| [Q Buscar aplicaciones                (x)]  [rejilla v]|
|--------------------------------------------|
| Fijadas                                    |
|  +------+ +------+ +------+ +------+       |
|  | 40px | | 40px | | 40px | | 40px |       |
|  | Chat | |Cámara| | Mapas| |Música|       |
|  +------+ +------+ +------+ +------+       |
|  +------+ +------+                          |
|  | ...  | | ...  |                          |
|--------------------------------------------|
| Todas las apps                             |
|  A                                         |
|   [24] Agenda                              |
|   [24] Ajustes                             |
|  C                                         |
|   [24] Cámara                              |
|   [24] Chat                                |
|   ...                                      |
+--------------------------------------------+
```

- Colocación: junto al borde de la pantalla donde está la barra de tareas (se calcula comparando
  `QScreen::geometry()` con `availableGeometry()`); si no hay ninguna detectable, esquina inferior izquierda
  de la pantalla del puntero. Con la bandeja visible y `QSystemTrayIcon::geometry()` válido, se alinea a esa
  esquina. Margen de 8 al borde.
- Tamaño fijo 440 x 600 (se adapta a pantallas pequeñas: nunca más del 90 % del área disponible), radio 10, sin
  redimensionar. Altura de la cabecera 44 (búsqueda arriba).
- Fijadas: hasta 12, en teselas de 96 x 84 (icono 40 por defecto, deslizador de 32 a 56, etiqueta debajo con
  elipsis). Se reordenan arrastrando (`setMovement(Snap)`, `setDragDropMode(InternalMove)`). Sin fijadas: una
  línea gris «Fija tus apps con clic derecho > Fijar en Inicio.» (`home.pinned.empty`).
- Todas las apps: lista con icono de 24 y filas de 36, orden alfabético (o recientes si se elige) con cabeceras
  de letra; ocupa el resto de la altura y es lo único que se desplaza (las fijadas ocupan su altura fija).
- Con texto en la búsqueda desaparecen las fijadas y las letras; queda una sola lista plana de resultados.
- Widgets: dos `QListView` en un `QVBoxLayout` (fijadas en `IconMode` con `HomeProxy(onlyPinned)`; todas en
  `ListMode` con `LetterHeaderModel`), dos `QLabel` de sección en negrita, `QLineEdit` y `QToolButton` del
  estilo. Mismo `AppDelegate` con modo «tesela» y modo «fila».
- Se cierra con Esc, pérdida del foco y, por defecto, al abrir una app.

#### 7.5.3 Lista

Popup estrecho, pensado para teclado, al estilo de un menú clásico o KDE Kickoff.

```
+--------------------------------+
| [Q Buscar aplicaciones    (x)] [rejilla v]|
|--------------------------------|
| Favoritas                      |
|  [ ] Chat                 Ctrl+1|
|  [ ] Cámara               Ctrl+2|
| Recientes                      |
|  [ ] Notas                     |
|  [ ] Mapas                     |
| Todas las apps                 |
|  [ ] Agenda                    |
|  [ ] Ajustes                   |
|  [ ] Cámara                    |
|  ...                           |
+--------------------------------+
```

- Colocación: junto al icono de la bandeja si `QSystemTrayIcon::geometry()` es válido; si no, igual que el
  Menú compacto. Tamaño 320 x 480 (mínimo 280 x 320, máximo 90 % del área disponible), radio 8.
- Contenido, en una sola lista: «Favoritas» (las fijadas, en su orden), «Recientes» (hasta 5; solo cuando el
  orden es «Recientes primero»), «Todas las apps» en orden alfabético sin letras. Las cabeceras son filas no
  seleccionables. Icono de 24 por defecto (deslizador de 16 a 32), fila de 32. No se repiten apps entre
  Favoritas y Recientes; Todas las apps las incluye todas.
- Pensada para teclado: escribir en cualquier momento va a la búsqueda; flechas arriba y abajo; Inicio y
  Fin; Re Pág y Av Pág; Intro abre; Mayús+Intro abre como pantalla del teléfono; Ctrl+1..9 (Cmd+1..9 en
  macOS) abren la favorita 1 a 9, y esa pista se muestra a la derecha de la fila; tecla Menú para el menú
  contextual.
- Widgets: un solo `QListView` en `ListMode` con `LetterHeaderModel` sin letras (solo secciones), delegado con
  modo «fila» y pista de atajo alineada a la derecha; `QLineEdit` arriba y `QToolButton` del estilo.
- Se cierra con Esc, pérdida del foco y, por defecto, al abrir una app.

#### 7.5.4 Búsqueda primero (especificado, no se entrega aún)

Un cuadro de búsqueda único sobre una lista corta.

```
+----------------------------------------------+
| [Q Escribe el nombre de una app            ] |
|----------------------------------------------|
| Fijadas                                      |
|  [32] Chat                                   |
|  [32] Cámara                                 |
|  [32] Mapas                                  |
+----------------------------------------------+
```

- Ancho 560, centrado en horizontal y a un 28 % de la altura de la pantalla; la altura crece con los
  resultados (hasta 8 filas de 40). Sin texto: muestra las fijadas (hasta 8) bajo el título «Fijadas»; con
  texto: coincidencias ordenadas por relevancia (empieza por el texto primero, después contiene).
- Intro abre el primer resultado; flechas navegan; Esc y pérdida del foco cierran.
- Widgets: `QLineEdit` de 56 de alto con la fuente un 30 % mayor y un `QListView` en `ListMode`, ajustado con
  `adjustSize()` según el número de filas.

### 7.6 Ajustes de Inicio y su almacenamiento

Ajustes comunes, por dispositivo:

| Ajuste | Control | Valores y por defecto | Estilos donde aplica |
|---|---|---|---|
| Estilo | combo (y el botón de estilo de la ventana) | `grid`, `menu`, `list` (`search` reservado); por defecto según sistema (7.5) | todos |
| Tamaño de iconos | `QSlider` con valor | rango por estilo (grid 64 a 128, menu 32 a 56, list 16 a 32); defecto 96, 40, 24 | todos |
| Mostrar nombres | casilla | sí | solo Cuadrícula grande (los demás siempre muestran el nombre) |
| Orden | combo | `alpha` (Alfabético) o `recent` (Recientes primero); defecto `alpha` | todos |
| Apps fijadas | gestionadas desde el menú contextual y arrastrando | máximo 12; vacías por defecto | Menú compacto y Lista |
| Cerrar Inicio al abrir una app | casilla | sí | todos |
| Recordar la posición donde lo dejo | casilla | no | todos |

Dónde viven:

- Centro de control: en el panel de cada dispositivo, un grupo «Presentación de Inicio» (8.4) con todos los
  controles de la tabla y, para las fijadas, el texto «%n app(s) fijada(s)» con el botón «Quitar todas las
  fijadas». Un botón «Restablecer presentación» borra las claves del dispositivo y vuelve a los valores por
  defecto.
- Ventana de Inicio: solo el cambio rápido de estilo y «Más ajustes...» (7.2). Ningún otro ajuste se edita
  desde la ventana, para que no haya dos sitios.
- Menú contextual de una app (3.1): «Fijar en Inicio» / «Quitar de Inicio». Si ya hay 12 fijadas, el aviso es
  `home.pin.full` y no se fija.

Almacenamiento: por dispositivo, en el grupo `devices/<id>/` del mismo `QSettings` que usa `Config` (el
registro de dispositivos conocidos de 9.2); no son ajustes globales de Ajustes ni de la pestaña Avanzado.

| Clave | Tipo | Valor por defecto |
|---|---|---|
| `launchpadStyle` | texto: `grid`, `menu`, `list`, `search` | según sistema (no se escribe hasta cambiarlo) |
| `launchpadIconSize` | entero (píxeles lógicos) | según estilo; se guarda un tamaño por estilo sin añadir claves: el entero vale para el estilo actual y al cambiar de estilo se recorta al rango del estilo nuevo |
| `launchpadShowLabels` | booleano | verdadero |
| `launchpadSort` | texto: `alpha`, `recent` | `alpha` |
| `launchpadPinned` | lista de ids de paquete, en orden | vacía |
| `launchpadCloseOnOpen` | booleano | verdadero |
| `launchpadRememberPosition` | booleano | falso |
| `launchpadGeometry` | bytes de `saveGeometry()`, solo si hay posición recordada | ausente |
| `launchpadRecents` | lista de ids de paquete, la más reciente primero, máximo 10 | vacía |

`launchpadShowLabels`, `launchpadRememberPosition`, `launchpadGeometry` y `launchpadRecents` se añaden a las
cinco claves de partida porque los ajustes comunes y el orden por recientes los necesitan. Un dispositivo
olvidado (8.4) pierde todo el grupo `devices/<id>/`. Una clave inválida se ignora y se usa el valor por
defecto, sin mensaje.

## 8. Centro de control de dispositivos

### 8.1 Ventana y puntos de entrada

- Clase `ControlCenterWindow : QWidget`, ventana normal (con barra de título), instancia única, 760 x 520
  por defecto, mínimo 600 x 420, recuerda tamaño y posición. Título «Centro de control».
- Entradas: menú de bandeja «Centro de control...» (después de «Mostrar lanzador»); acción nueva en la barra de
  herramientas de la ventana principal, solo icono, tooltip «Centro de control»; menú Dispositivos > «Centro
  de control...»; atajo Ctrl+Shift+D (Cmd+Shift+D en macOS). `Ctrl+,` / `Cmd+,` se queda para Ajustes, porque
  es el atajo estándar de preferencias de cada sistema y el Centro de control no lo es.
- Entradas de Inicio, para que se puedan abrir sin pasar por el Dock: botón «Inicio» (icono de rejilla) junto
  al combo de dispositivos de la cabecera de la ventana principal; atajo Ctrl+Shift+H (Cmd+Shift+H); en la
  bandeja, «Abrir Inicio» (acción directa con un dispositivo conocido; submenú con la lista de dispositivos
  cuando hay dos o más).

### 8.2 Estructura: lista de tarjetas y panel de detalle

Maestro y detalle: a la izquierda una lista de tarjetas (una por dispositivo CONOCIDO, conectado o no), a la
derecha el panel del dispositivo elegido. Cuando la ventana es más estrecha de 640, el panel de detalle pasa
debajo de la lista (`QSplitter` vertical). Se elige un dispositivo al abrir: el actual del combo, o el primero.

```
+--------------------------------------------------------------------+
| Centro de control                                                  |
|--------------------------------------------------------------------|
| +----------------------------+ | [icono 64]  Pixel 7               |
| | [ico] Pixel 7        (v)   | |  [Cambiar icono...]               |
| |       USB · Emparejado     | |  Nombre  [Pixel 7             ]   |
| |       Ahora                | |          [Restablecer nombre]     |
| +----------------------------+ |                                   |
| | [ico] Tableta salón  (!)   | |  Conexión         USB             |
| |       Sin conexión · Empar.| |  Emparejamiento   Emparejado      |
| |       Visto el 12 dic 2026 | |  App FUP          Instalada · 1.1.0|
| +----------------------------+ |  Última conexión  Ahora           |
| | [ico] Z Fold         (!)   | |  Identificador    R58M123ABC      |
| |       Sin conexión · No emp| |                                   |
| |       Nunca                | |  Conexión                         |
| +----------------------------+ |   [Reconectar]  [Desemparejar]    |
|                                |  Inicio                           |
|                                |   [Abrir Inicio]                  |
|                                |   [Agregar lanzador de Inicio]    |
|                                |   [Anclar al Dock]                |
|                                |  Aplicaciones de este dispositivo |
|                                |   [Agregar todos los lanzadores]  |
|                                |   [Quitar todos los lanzadores]   |
|                                |  ------------------------------   |
|                                |   [Olvidar dispositivo...]        |
+--------------------------------------------------------------------+
```

Tarjeta (fila de `QListWidget` con widget propio, altura 72):

- Icono del dispositivo a 48 (a la izquierda), nombre en negrita con elipsis, segunda línea «Conexión ·
  Emparejamiento» en color normal, tercera línea en color secundario con la última conexión. Glifo a la derecha:
  Check si está conectado y listo, Alert si no (siempre acompañado de texto).
- Conexión: «USB», «Wi-Fi (TCP)» o «Sin conexión». Emparejamiento: «Emparejado», «No emparejado»,
  «Emparejando...», «App antigua» (los mismos cuatro estados de `DeviceStatusWidget`).
- Última conexión: «Ahora» si está conectado; «Hoy a las 14:32»; o la fecha larga local («12 dic 2026»);
  «Nunca» si solo se conoce por haberlo detectado sin llegar a conectar. Se formatea con `QLocale`.
- Orden: conectados primero, después por última conexión descendente. Se reordena al cambiar el estado, sin
  perder la selección.
- `accessibleName` de la tarjeta: frase completa («Pixel 7, USB, Emparejado, conectado ahora»).
- Lista vacía: estado vacío central «Aún no hay dispositivos» con «Configurar teléfono...».

### 8.3 Edición de nombre e icono

- Nombre: `QLineEdit` siempre editable en el panel, máximo 40 caracteres, se recorta de espacios y se guarda al
  pulsar Intro o al perder el foco. Vacío equivale a restablecer. El marcador de posición es el modelo que
  informa el dispositivo. Texto plano siempre (sin HTML). «Restablecer nombre» vuelve al modelo.
- Icono: el botón «Cambiar icono...» (y un clic sobre el icono grande) abre un `QDialog` pequeño.

```
+----------------------------------------+
|  Icono del dispositivo                 |
|                                        |
|   [teléfono]  [tableta]  [plegable]    |
|    Teléfono    Tableta    Plegable     |
|                                        |
|   [Elegir imagen...]  [Restablecer]    |
|                                        |
|                 [Cancelar]  [Aceptar]  |
+----------------------------------------+
```

- Tres preajustes en una fila de `QToolButton` exclusivos (56 x 56, seleccionado con borde de resaltado de 2 px
  y marca Check en la esquina, nunca solo color). Se dibujan en código con `popup_style` (glifos nuevos
  `Tablet` y `Foldable`, además del `Phone` que ya existe) sobre un cuadrado redondeado con la paleta, así
  que sirven en claro y en oscuro y no hace falta ningún archivo de imagen.
- «Elegir imagen...»: `QFileDialog` con filtro PNG, JPG y SVG, máximo 5 MB. La imagen se recorta al centro en
  cuadrado, se reduce a 256 x 256 y se guarda como PNG en la carpeta de datos de FUP, nombre por id de
  dispositivo. Imagen no válida: texto `cc.icon.err` bajo los botones, el diálogo no se cierra. Un icono
  personalizado conserva sus colores (no se tiñe).
- «Restablecer» vuelve al preajuste «Teléfono». Valor por defecto de un dispositivo nuevo: «Teléfono».
- El cambio se aplica al pulsar Aceptar y se refleja en el acto en todos los lugares de 8.6.

### 8.4 Acciones y reglas

Los botones son `QPushButton` de ancho completo del panel, agrupados con `QGroupBox` sin borde y título.

| Grupo | Botón | Habilitado cuando | Efecto y comentario |
|---|---|---|---|
| Conexión | Reconectar | siempre (se desactiva mientras reconecta) | misma acción que la bandeja; mensaje en el pie del Centro de control «Reconectando con %1...» |
| Conexión | Emparejar / Desemparejar | conectado; el texto cambia según el estado | `sendPair(true)` / `unpair()`, igual que la franja de estado |
| Inicio | Abrir Inicio | siempre | abre `HomeWindow` del dispositivo |
| Inicio | Agregar lanzador de Inicio / Quitar lanzador de Inicio | plataforma admite lanzadores | crea o quita el lanzador de 7.4; el texto cambia, nunca hay los dos |
| Inicio | Anclar al Dock / Quitar del Dock (macOS) o Mostrar lanzador (Windows y Linux) | el lanzador de Inicio existe (en macOS, si no existe se crea al pulsar) | confirmación en macOS (7.4) |
| Aplicaciones | Agregar todos los lanzadores | plataforma admite, hay lista de apps y falta alguno | mismo flujo, confirmación y mensajes que 3.2 para este dispositivo (no usa la lista filtrada de la ventana principal) |
| Aplicaciones | Quitar todos los lanzadores | alguno existe | igual, confirma siempre |
| (separado) | Olvidar dispositivo... | siempre | ver abajo |

Reglas generales:

- Un dispositivo sin conexión no puede emparejarse ni ofrecer «Reconectar» con éxito garantizado: «Emparejar»
  queda desactivado con el tooltip «Conecta el dispositivo para usar esto». Las acciones de lanzadores y de
  Inicio siguen disponibles sin conexión (solo escriben archivos locales).
- Si la plataforma no admite lanzadores nativos, los grupos Inicio (salvo «Abrir Inicio») y Aplicaciones no se
  muestran.
- Mientras corre una acción larga (crear muchos lanzadores) los botones del panel se desactivan y el pie
  muestra el progreso (`msg.launcher.progress`).

Olvidar dispositivo: `QMessageBox::Warning`, botones «Olvidar» y «Cancelar» (por defecto Cancelar). Texto
`cc.forget.body`. Acciones: se quitan sus lanzadores (Inicio y apps), nombre, icono, token de emparejamiento
y caché de iconos; el dispositivo desaparece de la lista y del combo. Si sigue conectado por USB, vuelve a
aparecer como dispositivo nuevo, con nombre e icono por defecto y sin emparejar; el diálogo lo dice. La app
del teléfono no se desinstala.

Grupo «Presentación de Inicio» (en el mismo panel, entre «Inicio» y «Aplicaciones de este dispositivo»):

```
  Presentación de Inicio
   Estilo            [Cuadrícula grande v]
   Tamaño de iconos  [----o------]  96
   [x] Mostrar nombres                 (solo Cuadrícula grande)
   Orden             [Alfabético v]
   [x] Cerrar Inicio al abrir una app
   [ ] Recordar la posición donde lo dejo
   3 apps fijadas    [Quitar todas las fijadas]
   [Restablecer presentación]
```

Los cambios se aplican en el acto (sin Aceptar: este panel no tiene botones de diálogo) y se reflejan en
la ventana de Inicio si está abierta. Controles: `QComboBox`, `QSlider` horizontal con `QLabel` de valor,
`QCheckBox`, `QPushButton`. Con el dispositivo sin conexión también se pueden editar. El rango del deslizador
cambia al cambiar de estilo (7.6). Los textos del grupo, en la tabla de 9.3.

### 8.5 Cambios que tocan lanzadores existentes

Cambiar el nombre o el icono cuando existe el lanzador de Inicio reescribe el lanzador. Antes de aplicar, una
confirmación corta (`cc.rename.launcher.*`): en macOS avisa de que, si estaba anclado en el Dock, FUP lo
vuelve a anclar con el nombre nuevo. Los lanzadores de apps individuales no cambian de icono (usan el icono de
la app), pero sí de nombre cuando hay dos o más dispositivos (7.4).

### 8.6 Dónde se usan el nombre y el icono

| Lugar | Nombre | Icono |
|---|---|---|
| Combo de dispositivos de la ventana principal | texto del elemento (sin nombre propio, el modelo); los dispositivos que no están listos llevan el sufijo «(sin conexión)» | icono del dispositivo a 20 px; sustituye al icono de estado actual, el estado sigue visible en la franja de estado y en el sufijo |
| Menú de bandeja (`trayLine`) y «Abrir Inicio» | sí | no (los menús de bandeja no llevan iconos) |
| Título de las ventanas de apps (scrcpy) | «App · Nombre» solo si hay dos o más dispositivos conocidos; con uno, solo la app como hoy | no |
| Título de Inicio, cabecera de Inicio | «Apps de %1» | icono de 24 en la cabecera |
| Lanzador nativo de Inicio | «Apps de %1» | icono del dispositivo |
| Ventana de «Abrir como pantalla del teléfono» (scrcpy) | nombre del dispositivo como título | icono del dispositivo en la ventana. Sin verificar: scrcpy lee la variable de entorno `SCRCPY_ICON_PATH` y nuestro fork debe confirmarlo; en macOS el icono del Dock puede seguir siendo el de scrcpy. Se pasa la variable al proceso y, si no funciona, no se hace nada más |
| Centro de control | sí | sí |
| Franja de estado y popups de llamadas | nombre en el texto si se muestra el dispositivo | avatar de llamadas sin cambios |

## 9. Cambios en secciones anteriores, orden y textos nuevos

### 9.1 Cambios en el diseño ya escrito

- 3.3 (menú de bandeja): se añaden «Abrir Inicio» y «Centro de control...» justo después de «Mostrar
  lanzador», con un separador antes de «Reconectar».
- 4.1 (ventana principal): la cabecera gana el botón «Inicio»; la barra de herramientas gana la acción «Centro
  de control»; el menú Dispositivos gana «Centro de control...»; Ayuda no cambia.
- 4.4 (atajos): se añaden Ctrl+Shift+D (Centro de control) y Ctrl+Shift+H (Inicio del dispositivo actual).
- 3.1 (menú del botón de app): se añade, en el grupo del lanzador, «Fijar en Inicio» / «Quitar de Inicio»
  (la entrada cambia de texto según el estado, igual que la de lanzador), antes de «Agregar lanzador». Aplica
  también al menú de Inicio, porque ambos usan `AppMenuBuilder`.
- 4.1 (orden de la lista de apps de la ventana principal): sin cambios; la ventana principal no cambia de
  composición por Inicio.
- 5 (Ajustes): sin cambios; el nombre y el icono no son ajustes, viven en el Centro de control.

### 9.2 Orden de implementación (añadidos a 6.1)

Tras el paso 5: extraer `AppMenuBuilder` y crear `HomeModel`, `HomeProxy` y `AppDelegate` (7.2); la ventana principal
conserva sus `QToolButton`, solo comparte el modelo y el menú; después el registro persistente de dispositivos conocidos (nombre, icono, última conexión;
estado en `Config`, no son ajustes de usuario), `ControlCenterWindow`, `HomeWindow` con el estilo Cuadrícula grande, luego Menú compacto y Lista, el host `home` en
`parseLaunchUrl` y el lanzador de Inicio en el writer (macOS primero). El anclado al Dock se deja para el
final y se prueba solo en macOS. Verificación de elena con dos dispositivos conocidos (uno conectado) y con el
teléfono sin conexión.

### 9.3 Tabla de cadenas nuevas de las secciones 7 y 8

| id | Español | English (texto fuente) |
|---|---|---|
| home.title | Apps de %1 | Apps on %1 |
| home.close | Cerrar Inicio | Close Home |
| home.window.name | Inicio de %1 | Home of %1 |
| home.offline.banner | %1 está sin conexión | %1 is offline |
| home.offline.cached | Mostrando la última lista guardada. | Showing the last saved list. |
| home.unknown.title | Dispositivo no encontrado | Device not found |
| home.unknown.body | FUP no conoce este dispositivo. Ábrelo desde el Centro de control o conéctalo de nuevo. | FUP does not know this device. Open it from the Control center or connect it again. |
| home.btn.control | Centro de control | Control center |
| home.btn.open_control | Abrir Centro de control | Open Control center |
| home.header.button | Inicio | Home |
| home.menu.tray | Abrir Inicio | Open Home |
| home.reveal | Mostrar lanzador | Show launcher |
| home.pin.hint.win | Arrastra el lanzador a la barra de tareas o haz clic derecho y elige «Anclar a la barra de tareas». | Drag the launcher to the taskbar or right-click it and choose «Pin to taskbar». |
| home.pin.hint.linux | Arrastra el lanzador al panel o al dock de tu escritorio. | Drag the launcher to your desktop's panel or dock. |
| home.launcher.added | Lanzador de Inicio creado: %1 | Home launcher created: %1 |
| home.launcher.removed | Lanzador de Inicio quitado: %1 | Home launcher removed: %1 |
| dock.pin | Anclar al Dock | Pin to Dock |
| dock.unpin | Quitar del Dock | Remove from Dock |
| dock.confirm.title | Anclar al Dock | Pin to Dock |
| dock.confirm.body | Para anclar el lanzador, FUP añade una entrada a las preferencias del Dock y lo reinicia un instante. El resto de tu Dock no cambia. | To pin the launcher, FUP adds an entry to the Dock preferences and restarts the Dock for a moment. The rest of your Dock does not change. |
| dock.confirm.ok | Anclar | Pin |
| dock.pinned | Anclado al Dock: %1 | Pinned to the Dock: %1 |
| dock.unpinned | Quitado del Dock: %1 | Removed from the Dock: %1 |
| dock.fail | No se pudo anclar al Dock. Arrastra el lanzador al Dock desde su carpeta. | Could not pin to the Dock. Drag the launcher to the Dock from its folder. |
| cc.title | Centro de control | Control center |
| cc.menu | Centro de control... | Control center... |
| cc.tooltip | Centro de control | Control center |
| cc.empty.title | Aún no hay dispositivos | No devices yet |
| cc.empty.body | Conecta un teléfono y aparecerá aquí. | Connect a phone and it will appear here. |
| cc.conn.usb | USB | USB |
| cc.conn.tcp | Wi-Fi (TCP) | Wi-Fi (TCP) |
| cc.conn.offline | Sin conexión | Offline |
| cc.paired.yes | Emparejado | Paired |
| cc.paired.no | No emparejado | Not paired |
| cc.paired.pending | Emparejando... | Pairing... |
| cc.paired.legacy | App antigua | Old app |
| cc.card.line | %1 · %2 | %1 · %2 |
| cc.card.name | %1, %2, %3, %4 | %1, %2, %3, %4 |
| cc.app.installed | Instalada · versión %1 | Installed · version %1 |
| cc.app.missing | No instalada | Not installed |
| cc.app.unknown | Desconocido (sin conexión) | Unknown (offline) |
| cc.seen.now | Ahora | Now |
| cc.seen.today | Hoy a las %1 | Today at %1 |
| cc.seen.date | Visto el %1 | Last seen %1 |
| cc.seen.never | Nunca | Never |
| cc.f.connection | Conexión | Connection |
| cc.f.pairing | Emparejamiento | Pairing |
| cc.f.app | App FUP | FUP app |
| cc.f.seen | Última conexión | Last seen |
| cc.f.id | Identificador | Identifier |
| cc.name.label | Nombre | Name |
| cc.name.placeholder | Nombre del dispositivo | Device name |
| cc.name.reset | Restablecer nombre | Reset name |
| cc.icon.change | Cambiar icono... | Change icon... |
| cc.icon.title | Icono del dispositivo | Device icon |
| cc.icon.phone | Teléfono | Phone |
| cc.icon.tablet | Tableta | Tablet |
| cc.icon.foldable | Plegable | Foldable |
| cc.icon.custom | Elegir imagen... | Choose image... |
| cc.icon.reset | Restablecer | Reset |
| cc.icon.filter | Imágenes (*.png *.jpg *.jpeg *.svg) | Images (*.png *.jpg *.jpeg *.svg) |
| cc.icon.err | No se pudo usar esa imagen. Elige un PNG, JPG o SVG de menos de 5 MB. | Could not use that image. Choose a PNG, JPG or SVG under 5 MB. |
| cc.group.connection | Conexión | Connection |
| cc.group.home | Inicio | Home |
| cc.group.apps | Aplicaciones de este dispositivo | Apps on this device |
| cc.act.reconnect | Reconectar | Reconnect |
| cc.act.pair | Emparejar | Pair |
| cc.act.unpair | Desemparejar | Unpair |
| cc.act.open_home | Abrir Inicio | Open Home |
| cc.act.add_home | Agregar lanzador de Inicio | Add Home launcher |
| cc.act.remove_home | Quitar lanzador de Inicio | Remove Home launcher |
| cc.act.forget | Olvidar dispositivo... | Forget device... |
| cc.tip.offline | Conecta el dispositivo para usar esto | Connect the device to use this |
| cc.msg.reconnecting | Reconectando con %1... | Reconnecting to %1... |
| cc.msg.forgotten | Dispositivo olvidado: %1 | Device forgotten: %1 |
| cc.forget.title | ¿Olvidar %1? | Forget %1? |
| cc.forget.body | FUP quitará este dispositivo de la lista y borrará su nombre, su icono, su emparejamiento, su caché de iconos y sus lanzadores. La app del teléfono no se desinstala. Si sigue conectado por USB, volverá a aparecer como dispositivo nuevo y tendrás que emparejarlo otra vez. | FUP will remove this device from the list and delete its name, icon, pairing, icon cache and launchers. The app on the phone is not uninstalled. If it is still connected by USB it will reappear as a new device and you will have to pair it again. |
| cc.forget.ok | Olvidar | Forget |
| cc.rename.launcher.title | Actualizar el lanzador de Inicio | Update the Home launcher |
| cc.rename.launcher.body | Este dispositivo tiene un lanzador de Inicio. Se actualizará con el nombre y el icono nuevos. En macOS, si estaba en el Dock, FUP lo vuelve a anclar. | This device has a Home launcher. It will be updated with the new name and icon. On macOS, if it was in the Dock, FUP pins it again. |
| cc.device.suffix_offline | %1 (sin conexión) | %1 (offline) |
| cc.title.app_device | %1 · %2 | %1 · %2 |
| home.style.grid | Cuadrícula grande | Large grid |
| home.style.menu | Menú compacto | Compact menu |
| home.style.list | Lista | List |
| home.style.search | Búsqueda primero | Search first |
| home.style.switch | Cambiar estilo de Inicio | Change Home style |
| home.style.more | Más ajustes... | More settings... |
| home.pinned | Fijadas | Pinned |
| home.pinned.empty | Fija tus apps con clic derecho > Fijar en Inicio. | Pin your apps with right-click > Pin to Home. |
| home.all | Todas las apps | All apps |
| home.favorites | Favoritas | Favorites |
| home.recent | Recientes | Recent |
| home.search.big | Escribe el nombre de una app | Type an app name |
| home.pin | Fijar en Inicio | Pin to Home |
| home.unpin | Quitar de Inicio | Remove from Home |
| home.pin.full | Ya hay 12 apps fijadas. Quita una para fijar otra. | 12 apps are already pinned. Remove one to pin another. |
| home.set.group | Presentación de Inicio | Home presentation |
| home.set.style | Estilo | Style |
| home.set.size | Tamaño de iconos | Icon size |
| home.set.labels | Mostrar nombres | Show names |
| home.set.sort | Orden | Order |
| home.sort.alpha | Alfabético | Alphabetical |
| home.sort.recent | Recientes primero | Recent first |
| home.set.close | Cerrar Inicio al abrir una app | Close Home when an app opens |
| home.set.remember | Recordar la posición donde lo dejo | Remember where I leave it |
| home.set.pinned.count | %n app(s) fijada(s) (numerus) | %n pinned app(s) (numerus) |
| home.set.pinned.clear | Quitar todas las fijadas | Remove all pinned |
| home.set.reset | Restablecer presentación | Reset presentation |
