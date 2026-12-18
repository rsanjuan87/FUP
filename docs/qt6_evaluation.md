# Evaluacion: migrar FUP de Qt 5.15 a Qt 6

Fecha: 2026-12-17. Autor: pablo. Estado: evaluacion, sin cambios de codigo.
Base: worktree `agent_a`, rama `swarm/talia`, Qt 5.15.19 (Homebrew `qt@5`, keg-only), qmake.

## Resumen

Recomendacion: **migrar despues de esta ronda de UI**, no ahora y no "nunca".
El costo de codigo es bajo (el codigo ya esta casi limpio de APIs eliminadas). La ganancia
de apariencia nativa en macOS es pequena porque la ronda actual de UI ya va por el camino
de codigo nativo propio (NSVisualEffectView, barra de titulo unificada). Lo que si cambia
con Qt 6 es Windows 11, Wayland y vida util de la plataforma (Qt 5 esta fuera de soporte
abierto).

## 1. Que gana FUP de verdad con Qt 6

| Area | Qt 5.15 + codigo nativo | Qt 6 | Ganancia real para FUP |
|---|---|---|---|
| macOS: estilo de widgets | Estilo `macintosh` clasico; el repo ya pinta sus propios widgets (`app/ui/fup_*`) y planea `mac_effects` (NSVisualEffectView, barra unificada, colores del sistema) | El estilo `macOS` de 6.x esta mejor mantenido, pero FUP casi no usa widgets estandar | Baja. Lo visible lo dibuja el kit propio |
| macOS: modo oscuro | Qt 5.15 sigue la apariencia con `QPalette` desde 5.15 en parte; hay que reaccionar a `PaletteChange` (el codigo ya tiene 7 referencias a palette/dark) | `QStyleHints::colorScheme()` y la senal `colorSchemeChanged` (6.5+), `setColorScheme` (6.8) | Media: API limpia en vez de heuristicas; se puede hacer con `.mm` en 5.15 |
| High-DPI | Funciona con `AA_UseHighDpiPixmaps` (1 uso en `main.cpp:167`) | Siempre activo, escalas fraccionarias con politica configurable | Media en Windows/Linux, casi nula en macOS (Retina ya va bien) |
| Windows 11 | Estilo `windowsvista`; sin esquinas ni Mica | Estilo `windows11` (6.7+), modo oscuro en Windows, esquinas redondeadas | **Alta**, pero Windows nunca se ha compilado (`release_1_1_0.md`, item 2) |
| Wayland | Plugin `xcb` por defecto; Wayland con huecos en popups y tray | `QtWayland` mucho mas maduro | Media; Linux tampoco esta verificado |
| Soporte | Qt 5.15 LTS comercial; la comunidad ya no recibe parches | Soporte abierto | Estrategica |
| Superelipse (esquina continua) | No hay | No hay en widgets (solo Qt Quick, no en 6.x estable) | Ninguna. La nota de `design_system_fup.md:117` sobre "valorar Qt 6" no se justifica por esto |

Lo que **no** cambia: la transparencia/vibrancy de macOS se hace con NSVisualEffectView
en ambos, y Homebrew `qt@5` seguira disponible mientras alguien lo mantenga
(esto hay que confirmarlo, no lo pude verificar sin red).

## 2. Costo de migrar, medido en el codigo

Conteo de lineas con coincidencia en `app/` (cpp, h, ui, pri), incluidas las libs internas.
Total del codigo de `app/`: 21 781 lineas (`wc -l *.cpp *.h` en el nivel superior,
no cuenta `ui/` ni las libs). Metodo: `grep -rE`; son lineas, no archivos.

APIs eliminadas o que cambian de comportamiento:

| API | Ocurrencias | Accion |
|---|---|---|
| `QRegExp` | 0 | Nada |
| `QRegularExpression` | 62 | Nada, ya es la API de Qt 6 |
| `QDesktopWidget` / `desktop()` | 0 | Nada |
| `QStringRef`, `QMacToolBar`, `QTextCodec`, `QLinkedList`, `QMatrix` | 0 | Nada |
| `qrand`/`qsrand` | 2 | Cambiar a `QRandomGenerator` (cosa de minutos) |
| `endl` en `QTextStream` | 3 reales (`QAutostart/qautostart.cpp:80-82`) | Cambiar a `Qt::endl` (o `\n`) |
| `Qt::SkipEmptyParts` | 1 (`tools_manager.cpp:1129`) | Ya es sintaxis valida en Qt 6 |
| `AA_UseHighDpiPixmaps` | 1 (`main.cpp:167`) | Se puede borrar (deprecado) |
| `QProcess::start(program, args)` | 7 llamadas (`devicesmanager.cpp:82`, `Device.cpp:83,442,808`, `tools_manager.cpp:56,1040`, `native_launcher_writer_mac.cpp:63`) | Ya usan la forma programa + lista de argumentos, que sigue en Qt 6. La forma de cadena unica (eliminada) no aparece |
| `startDetached` | 2 | Revisar que no use la forma de cadena unica |
| `QOverload<...>::of(...)` | 23 | Siguen compilando; ejemplos: `configdialog.cpp:50`, `device_settings_panel.cpp:147,313`, `device_center.cpp:131`. Sustituibles por `qOverload` si molesta |
| Macros `SIGNAL`/`SLOT` | 3 `connect` activos en `main.cpp:231,242,245` (+3 comentados en `mainwindow.cpp`) | Siguen funcionando; migrar a punteros a miembro por limpieza |
| `QVariant` type API (`canConvert`, `userType`, `QVariant::Type`) | 1 | Revisar la linea |
| `globalPos()`/`pos()` en eventos de raton | 22 (incluye `pos()` de widgets, no todo es de eventos) | Revisar solo los de `QMouseEvent`: `globalPos()` esta obsoleto, usar `globalPosition()` |
| `QFontMetrics::width()` / `boundingRect` | 55 coincidencias muy amplias; no se separo `width(` de fontMetrics | Sin verificar: `width(QString)` esta eliminado en Qt 6 (`horizontalAdvance`). No hay `horizontalAdvance` en el codigo, asi que cualquier uso real de `fontMetrics().width(...)` fallara. Hay que compilar para contarlo |
| `QWheelEvent::delta()` | 0 | Nada |
| `QMutex`, `QtConcurrent` | 0 | Nada |
| `QSettings`, `QJson*`, `QNetwork*`, `QWebSocket` | 44, 103, 24, 32 | La API publica es compatible; `QNetworkReply::error` ya usa la senal `errorOccurred`? No lo confirme |
| `QT_VERSION` condicionales | 10 en `QSingleApp/singleapplication_p.cpp` | Ya tiene ramas para `>= 6.0.0` (lineas 256, 281, 422) |

Conclusion de codigo: **0 usos de las APIs mas dolorosas** (QRegExp, QDesktopWidget, QStringRef,
QMacToolBar, QTextCodec). El trabajo de portado real es del orden de 10 a 25 sitios,
dominado por `QFontMetrics::width` si aparece (hay que compilar para saberlo), mas las 3-4 ediciones
triviales. Estimacion (no medida): 1 a 2 dias de una persona para compilar y limpiar en macOS,
sin contar la verificacion visual.

Otros puntos:

- **qmake vs CMake**: Qt 6 sigue soportando qmake, pero esta en modo mantenimiento. Se puede
  migrar con qmake primero (`FUP.pro` casi no cambia: `QT += core gui svg network widgets websockets`
  existe igual; `QT += svg` pasa a necesitar `svgwidgets` solo si se usan `QSvgWidget`/`QGraphicsSvgItem`,
  y `fup_icon.cpp` solo usa `QSvgRenderer`, que sigue en `svg`). Pasar a CMake es opcional y es
  un cambio aparte, que impacta `package_macos.sh` y `FUP.pro` (`lrelease`, `embed_translations`,
  `QMAKE_INFO_PLIST`, `ICON`, `RC_ICONS`).
- **Grupo de modulos**: no hay `core5compat` necesario (no hay QRegExp ni QTextCodec).
  `QtWebSockets` y `QtSvg` existen en Qt 6 como modulos de primera clase (WebSockets pasa a
  llevarse bien con CMake `find_package(Qt6 COMPONENTS WebSockets)`). Se asume, no verificado
  localmente.
- **QSingleApp** (copia interna): ya trae ramas para Qt 6; solo hay que probar. **QAutostart**
  (copia interna): `endl` x3 y la rama `#elif defined(Q_OS_MAC)` hay que revisarla.
- **Archivos `.ui`**: 2 (`mainwindow.ui` 13 clases, `configdialog.ui` 29); uic de Qt 6 los
  acepta. Sin verificar.
- **`.mm` / Objective-C++**: hoy no hay ningun `.mm` en `app/`. `ui/mac_effects.h` documenta
  `mac_effects.mm` pero **el archivo no existe aun** y `FUP.pro` en este worktree no
  lista `ui/*.cpp` ni `mac_effects.mm`: el worktree esta a medias respecto de la ronda de UI.
  Eso es un argumento adicional para no migrar en paralelo.

## 3. Empaquetado, firma, traducciones, CI

- **`tools/package_macos.sh`** (307 lineas): tiene 3 supuestos de Qt 5 que hay que reescribir:
  1. `QT_PREFIX` por defecto `/opt/homebrew/opt/qt@5` (seria `/opt/homebrew/opt/qt`).
  2. Parches para `macdeployqt` (lineas 133-174: `libqsvgicon.dylib`, `libsharpyuv`).
     En Qt 6 pueden desaparecer o cambiar; hay que repetir el chequeo `otool -L`.
  3. Listas de frameworks permitidos/eliminados (`ALLOWED_FRAMEWORKS`, `REMOVE_FRAMEWORKS`, lineas 186-187):
     Qt 6 enlaza el plugin cocoa con `QtDBus`, `QtOpenGL`/`QtOpenGLWidgets` posiblemente y
     elimina `QtPrintSupport` o no segun la version. Hay que regenerar la lista. No verificado.
- **Tamano del bundle**: hoy 34 MB / dmg 18 MB segun `release_1_1_0.md` (cifra del script,
  no repetida aqui). Qt 6 suele pesar algo mas (frameworks mas grandes, mas dependencias
  `QtOpenGL`); estimacion, no medida. El `qt@5` instalado ocupa 211 MB en disco (medido con `du`).
- **Firma**: ad hoc (`codesign --force --deep --sign -`). Con Qt 6 sigue igual; sin Developer ID
  no hay notarizacion en ninguno de los dos casos. Qt 6 trae frameworks con estructura de versiones
  que el `--deep` ad hoc debe verificar de nuevo (`codesign --verify --deep --strict`).
- **Windows/Linux**: nunca compilados, asi que migrar ahora no rompe nada ya probado;
  y migrar despues significa verificar una sola vez en lugar de dos. En Windows, Qt 6 exige
  MSVC 2019+ y Windows 10+; Qt 5.15 corria en Windows 7/8. En Linux, `libqt6*` en las distros actuales.
- **Traducciones**: `fup_en_US.ts` y `fup_es.ts` (129 mensajes cada una); formato `.ts`
  compatible. `CONFIG += lrelease embed_translations` sigue funcionando en qmake de Qt 6.
  Con CMake pasa a `qt_add_translations`. En Qt 6.7+ `lupdate`/`lrelease` ya no requieren
  nada especial. Riesgo bajo.
- **CI**: **no existe** (`.github/workflows/` no existe; solo `.github/copilot-instructions.md`),
  asi que no hay nada que migrar. Es el mejor momento para crearlo directamente en Qt 6
  (matriz macOS/Windows/Linux con `jurplel/install-qt-action`), pero eso es trabajo nuevo.
- **Homebrew**: Qt 6 no esta instalado aqui. `brew list --versions | grep -i qt` solo devuelve
  `qt@5 5.15.19`. Instalar `qt` (6.x) pesa del orden de cientos de MB; no se instalo (solo lectura).
  No pude consultar `brew info qt` por la red bloqueada, asi que la version de `qt` actual de
  Homebrew no esta verificada.

## 4. Riesgos y orden de migracion

Riesgos:
1. **Tipografia y metricas**: `QFontMetrics::horizontalAdvance` y el redondeo high-DPI de Qt 6
   cambian anchos de texto; el kit propio (`fup_*`) usa 39 referencias a metricas y
   130 a estilo/palette. Hay riesgo visual de "1 px" en los popups, el sidebar y los chips.
   Mitigacion: capturas antes/despues.
2. **Mezclar dos cambios grandes**: la ronda actual toca 40+ archivos de `app/` y el
   worktree esta a medio hacer (faltan `mac_effects.mm` y las entradas de `FUP.pro`).
   Migrar a la vez impide atribuir regresiones.
3. **Bundle sin lanzar**: el bundle podado de Qt 5 ya nunca se arranco en un Mac limpio
   (`release_1_1_0.md`, item 7); con Qt 6 la poda de plugins puede romper `libqcocoa` si falta
   una dependencia.
4. **`QSingleApp`/`QAutostart`**: copias internas sin pruebas; sin test de escritorio en el repo.
5. **Dependencias de scrcpy/adb**: no cambian (procesos externos).
6. **Qt 6 desde Homebrew** se actualiza solo (version flotante), a diferencia de `qt@5`.
   Para builds reproducibles, fijar version.

Orden propuesto (despues de cerrar esta ronda de UI):
1. Cerrar la ronda de UI, fusionar a `dev` y verificar el bundle Qt 5 en un Mac limpio.
2. Rama `feature/qt6-port`: instalar `qt` (6.x) en una ruta aparte, compilar con qmake
   (`QT_PREFIX` variable) y arreglar errores de compilacion (previsto: `fontMetrics().width`,
   `globalPos`, `qrand`, `endl`).
3. Sustituir `AA_UseHighDpiPixmaps`, `SIGNAL/SLOT` activos y `QOverload` por limpieza opcional.
4. Pasar `package_macos.sh` a un `QT_PREFIX` parametrizado (Qt 5 y 6 funcionando a la vez
   durante la transicion) y regenerar `ALLOWED_FRAMEWORKS`.
5. Capturas comparativas macOS (claro/oscuro, Retina y 1x), QA de popups y llamadas.
6. Decidir CMake solo despues; no es necesario para Qt 6.
7. Crear CI nuevo ya en Qt 6 y compilar Windows/Linux por primera vez.

## 5. Recomendacion

**Migrar despues de esta ronda de UI.**

- Razon a favor de migrar: el codigo esta casi limpio (0 de QRegExp/QDesktopWidget/QStringRef/
  QMacToolBar/QTextCodec; 2 `qrand`, 3 `endl`, 1 `AA_UseHighDpiPixmaps`), `QSingleApp` ya trae
  ramas Qt 6, no hay CI ni builds de Windows/Linux que romper, y Qt 5 ya no recibe parches.
- Razon para esperar: la ganancia de apariencia nativa **en macOS** (la unica plataforma
  verificada) es baja porque la UI es propia (`fup_*`) y los efectos nativos van por
  `mac_effects` que funciona igual en Qt 5 y Qt 6; y el worktree esta a mitad de una ronda
  que toca casi toda la UI.
- Razon para no descartar: Windows 11 y Wayland solo se resuelven bien en Qt 6, y el costo
  de migrar crece con cada widget propio nuevo que mida texto.

Sin verificar: que compile con Qt 6 (no esta instalado), el numero real de
`QFontMetrics::width`, el tamano real del bundle Qt 6, el contenido de `ALLOWED_FRAMEWORKS`
para Qt 6, que `QNetworkReply` use ya `errorOccurred`, la version de `qt` en Homebrew.
