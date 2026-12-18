# Sistema de diseño de FUP

Documento de diseño para valeria y el resto de agentes de implementación. Sustituye el aspecto visual de
`docs/design_desktop_ui.md` (la lógica, los estados, las reglas y los ids de texto de ese documento siguen
vigentes; lo que cambia es cómo se dibuja y se anima). Qt 5.15 Widgets, C++17, qmake, más un archivo
Objective-C++ pequeño (`mac_effects.mm`) en macOS. Sin tecnología web. Sin `QWizard`, `QDialog` ni
`QMessageBox` de serie para las pantallas propias: todo es un kit de widgets pintados con `QPainter` y, solo
para lo que quede estándar (barras de desplazamiento, menús), QSS mínimo.

Dirección de diseño: la de Apple (claridad, deferencia, profundidad). Pocas cosas, mucho aire, jerarquía por
tamaño y peso del texto, color solo para lo que importa (acento y estados), materiales translúcidos para la
estructura, movimiento con física que nunca bloquea al usuario.

Reglas que se repiten en todo el documento:

- Un solo acento: el color de acento del sistema. Nada de degradados decorativos ni de tres colores de marca.
- Todo cálculo de color sale de tokens (sección 1.3). Ningún `QColor("#...")` suelto fuera de `fup_theme`.
- Todo movimiento sale de `SpringAnimation` (sección 3). Ningún `QPropertyAnimation` nuevo.
- Todo icono es monocromo, de plantilla, teñido por el color del texto (sección 4.3).
- Toda pantalla funciona en claro y oscuro, con transparencia reducida, con movimiento reducido y solo con
  teclado.
- Español neutral, tuteo. Los textos nuevos están en la sección 8 con su inglés; los ids existentes se reutilizan.

## 1. Fundamentos

### 1.1 Rejilla y espaciado

Rejilla base de 4 pt; todo se mide en múltiplos de 4, con 8 como paso habitual. Valores permitidos de espacio:
4, 8, 12, 16, 20, 24, 32, 40, 48, 64. Márgenes de ventana 24 (16 en popups y diálogos pequeños). Separación entre
grupos 24, entre filas de un mismo grupo 0 (separadas por línea fina), entre etiqueta y control 8.

Altura de controles: botón 32 (28 compacto, 44 en el onboarding), campo 28, fila de lista 32 (barra lateral) o
44 (formularios y filas de estado), cabecera de ventana 52. Zona mínima de clic 28 x 28.

### 1.2 Tipografía

Fuente: la del sistema, sin cargar ninguna (`QFontDatabase::systemFont(QFontDatabase::GeneralFont)`): San
Francisco en macOS, Segoe UI Variable / Segoe UI en Windows, la fuente de interfaz del escritorio en Linux. Las
cifras de progreso y de tiempo se dibujan en celdas de ancho fijo (Qt 5.15 no expone cifras tabulares).

El tamaño base `body` es el de la fuente del sistema (13 pt en macOS, 9 a 10 pt en Windows y Linux, que Qt ya
escala por DPI). Los demás roles son proporciones de `body`, para que respeten el tamaño de texto del sistema.
Valores en macOS (cuerpo 13 pt):

| Rol | Proporción | Tamaño | Peso | Tracking (px, `AbsoluteSpacing`) | Interlineado | Uso |
|---|---|---|---|---|---|---|
| displayTitle | 2,60 | 34 pt | Bold (`QFont::Bold`) | -0,68 (-2 %) | 1,10 | título del onboarding |
| largeTitle | 2,00 | 26 pt | Bold | -0,39 (-1,5 %) | 1,15 | título de pantalla vacía y de ventana |
| title | 1,55 | 20 pt | DemiBold | -0,20 (-1 %) | 1,20 | títulos de sección grandes, diálogos |
| lead | 1,15 | 15 pt | Normal | -0,05 | 1,45 | frase de apoyo del onboarding |
| headline | 1,00 | 13 pt | DemiBold | -0,08 | 1,30 | título de fila, de tarjeta, botones |
| body | 1,00 | 13 pt | Normal | 0 | 1,40 | texto corrido |
| callout | 0,92 | 12 pt | Normal | 0 | 1,35 | detalle secundario |
| caption | 0,85 | 11 pt | Medium (57) | +0,07 (+0,6 %) | 1,30 | etiquetas de badge, pies, tooltips |

Reglas: tracking negativo y proporcional en los títulos grandes, casi 0 en cuerpo, ligeramente positivo en
caption; el interlineado baja cuando el tamaño sube. Peso para jerarquía antes que tamaño. Un texto sobre un
material translúcido sube un peso (Normal a Medium) y 0,1 px de tracking para conservar la legibilidad.

Implementación: `FupTheme::font(Role)` devuelve un `QFont` con tamaño (`setPointSizeF`), peso y
`setLetterSpacing(QFont::AbsoluteSpacing, tracking)`. `FupLabel` (un `QWidget` que sustituye a `QLabel` en
el kit) usa `QTextLayout` con `QTextOption::WrapAtWordBoundaryOrAnywhere` y fija el interlineado por línea
(`QTextLine::setPosition` con la altura calculada), porque QSS no admite `line-height`. Elipsis con
`QFontMetrics::elidedText`. Texto siempre plano (`Qt::PlainText`).

### 1.3 Color: tokens claro y oscuro

Los tokens se resuelven en `FupTheme::color(Token)`. Fuente, por orden: (1) macOS, `NSColor` mediante
`mac_effects.mm` (`fup_systemColor(name)`: `windowBackgroundColor`, `controlBackgroundColor`,
`labelColor`, `secondaryLabelColor`, `tertiaryLabelColor`, `separatorColor`, `controlAccentColor`), resuelto
con la apariencia efectiva de la ventana; (2) Windows y Linux, derivado de `QPalette` (`Window`, `Base`,
`WindowText`, `Mid`, `Highlight`); (3) los valores de la tabla, si falta alguno. Oscuro se decide con
`FupTheme::isDark()` (luminosidad de `QPalette::Window` menor que 128, igual que `popup_style::isDark`). El
tema se recalcula con `QEvent::PaletteChange` y `ApplicationPaletteChange` y todo widget del kit se repinta.

| Token | Claro | Oscuro | Notas |
|---|---|---|---|
| background | #F6F6F8 | #1E1E20 | fondo de ventana |
| secondaryBackground | #FFFFFF | #2B2B2E | tarjetas, campos y filas sobre el fondo |
| groupedBackground | #EDEDF0 | #161618 | lienzo de Ajustes y Centro de control |
| sidebarFallback | #E9E9EC | #26262A | barra lateral sin material |
| label | #1D1D1F | #F5F5F7 | texto principal |
| secondaryLabel | rgba(60,60,67,0,60) | rgba(235,235,245,0,60) | texto secundario |
| tertiaryLabel | rgba(60,60,67,0,30) | rgba(235,235,245,0,30) | deshabilitado, marcadores |
| separator | rgba(0,0,0,0,10) | rgba(255,255,255,0,10) | línea fina de 1 px |
| fill | label al 6 % | label al 8 % | fondo de campos y botones secundarios |
| fillHover | label al 10 % | label al 12 % | |
| fillPressed | label al 14 % | label al 16 % | |
| accent | #007AFF | #0A84FF | color de acento del sistema (macOS `controlAccentColor`; Windows y Linux `QPalette::Highlight`) |
| accentText | accent oscurecido un 12 % | accent aclarado un 8 % | texto y enlaces en acento (contraste 4,5:1 o más) |
| success | #34C759 | #30D158 | |
| warning | #FF9500 | #FF9F0A | |
| danger | #FF3B30 | #FF453A | |
| tint(c) | c al 14 % | c al 20 % | fondo de badge, banner e icono de fila |

Reglas de contraste: texto de cuerpo 4,5:1 o más contra su fondo; texto grande (headline en adelante) 3:1 o
más. El relleno del botón primario en claro es `accent.darker(112)` y su etiqueta es blanca; un asistente
`FupTheme::onColor(bg)` elige blanco o negro por luminancia relativa, de modo que un acento amarillo del
sistema nunca da texto blanco ilegible. Ningún estado se comunica solo con color: siempre hay glifo o texto.
En modo de alto contraste de Windows (`QPalette` con colores de sistema de alto contraste) el kit deja de
pintar rellenos translúcidos, sube el borde a 2 px y usa `WindowText` y `Highlight` tal cual.

### 1.4 Radios, líneas y elevación

| Elemento | Radio |
|---|---|
| Contenido de ventana (esquinas del panel flotante) | 22 (Inicio grande), 14 (Menú compacto y Lista, popups), 0 en ventanas normales (el sistema redondea la ventana) |
| Tarjeta | 14 |
| Botón estándar | 10 (altura 32) |
| Botón del onboarding y botones de llamada | píldora (radio = mitad de la altura; 44 de alto = 22) |
| Campo de búsqueda y de texto | 8 |
| Control segmentado (pista / pulgar) | 8 / 6 |
| Badge | píldora |
| Icono de app en tarjeta | 22 % del lado (cuadrado redondeado continuo) |

Las esquinas son «continuas» a ojo: se dibujan con `QPainterPath::addRoundedRect` y radio constante; no hay
curva superelíptica en Qt 5.15 (valorar `RoundedSuperellipseBorder` solo si se pasa a Qt 6).

Líneas finas: 1 px lógico, `separator`, alineadas a píxel físico (`qRound(x * dpr) / dpr + 0,5 / dpr` en el
eje de la línea). Un borde de tarjeta es una línea fina completa; un separador de fila va con 16 de sangría.

Elevación (sombra dibujada, no `QGraphicsDropShadowEffect`: es lento y se ve mal en HiDPI). `FupShadow`
renderiza una vez un pixmap nueve-parches borroso por (nivel, radio, esquema) y lo cachea:

| Nivel | Uso | Sombra (desplazamiento y, desenfoque, alfa de negro) |
|---|---|---|
| e0 | filas, campos | ninguna, solo línea fina |
| e1 | tarjetas, pulgar de control segmentado | 0 / 1 / 3 / 0,08, más 0 / 0 / 1 / 0,06 |
| e2 | popups, toast, popover | 0 / 8 / 24 / 0,18 |
| e3 | Inicio grande, hojas, ventana flotante | 0 / 20 / 50 / 0,30 |

En oscuro el alfa sube 0,12 y se añade un filo claro de 1 px en el borde superior (blanco al 8 %): el material
«atrapa» la luz arriba. Una superficie más grande tiene sombra más profunda; no se apilan dos superficies
translúcidas claras una sobre otra.

## 2. Materiales

### 2.1 Qué es translúcido y qué no

| Superficie | Material macOS | Alternativa sólida (Windows, Linux, transparencia reducida) |
|---|---|---|
| Barra lateral de la ventana principal | `NSVisualEffectMaterialSidebar`, `BehindWindow` | `sidebarFallback` con línea fina a la derecha |
| Barra de título y barra de herramientas | transparentes sobre el contenido (barra de título unificada, 3.2) | `background` con línea fina inferior solo si hay contenido desplazado debajo |
| Inicio, Cuadrícula grande | `NSVisualEffectMaterialHUDWindow`, `BehindWindow` | `secondaryBackground` opaco, sombra e3 |
| Inicio, Menú compacto | `NSVisualEffectMaterialPopover`, `BehindWindow` | `secondaryBackground`, sombra e3 |
| Inicio, Lista | `NSVisualEffectMaterialMenu`, `BehindWindow` | `secondaryBackground`, sombra e3 |
| Popups de notificación y llamada | `NSVisualEffectMaterialPopover` | `secondaryBackground`, sombra e2 |
| Toast y tooltip | `NSVisualEffectMaterialHUDWindow` | `secondaryBackground`, sombra e2 |
| Hoja (alerta y confirmación) | `NSVisualEffectMaterialSheet`; si no existe, `WindowBackground` | `background`, sombra e3 |
| Contenido de ventana, Ajustes, tarjetas | sin material (colores sólidos) | igual |

El peso del material codifica la jerarquía: la estructura (barra lateral) es la más densa; lo que flota y
pide atención (popups, hojas) usa materiales más ligeros. El texto sobre material usa la regla de vibrancy de
1.2 (un peso más) y nunca gris plano: `secondaryLabel` sobre material se sustituye por `label` al 70 %.

### 2.2 `mac_effects.mm` (solo macOS)

Archivo único, compilado solo con `macx`, interfaz C++ en `mac_effects.h` (sin Objective-C en la cabecera):

```cpp
namespace mac_effects {
enum class Material { Sidebar, HUD, Popover, Menu, Sheet, WindowBackground };
enum class Blending { BehindWindow, WithinWindow };

// Pone un NSVisualEffectView bajo el contenido de Qt, cubriendo `region` (coordenadas del widget).
// Devuelve un identificador para actualizar o quitar. Seguro de llamar varias veces.
int  applyMaterial(QWidget *window, const QRect &region, Material m, Blending b, int cornerRadius = 0);
void updateRegion(int handle, const QRect &region);
void removeMaterial(int handle);

// Barra de título unificada: contenido a pantalla completa, barra transparente, sin título visible.
void useUnifiedTitleBar(QWidget *window, bool hideTitle = true);
void setTrafficLightsVisible(QWidget *window, bool minimize, bool zoom); // desactiva minimizar y zoom en el onboarding

bool reduceTransparency();     // NSWorkspace.accessibilityDisplayShouldReduceTransparency
bool reduceMotion();           // NSWorkspace.accessibilityDisplayShouldReduceMotion
bool increaseContrast();       // accessibilityDisplayShouldIncreaseContrast
QColor systemColor(const QString &name);   // ver 1.3
QColor accentColor();
void hapticLevelChange();      // NSHapticFeedbackManager performFeedbackPattern: Generic (si no hay trackpad, no hace nada)
void observeAccessibility(std::function<void()> changed); // NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification
}
```

Cómo se monta (valeria verifica en Qt 5.15; es la parte con más riesgo del kit):

1. El widget de nivel superior lleva `Qt::WA_TranslucentBackground` y su `paintEvent` deja transparente la
   región con material (`QPainter::setCompositionMode(CompositionMode_Source)` y `Qt::transparent`).
2. `applyMaterial` obtiene `NSView *qtView = (NSView *)window->winId()`, crea un `NSVisualEffectView` con
   `material`, `blendingMode`, `state = NSVisualEffectStateFollowsWindowActiveState`, y lo inserta con
   `[qtView.superview addSubview:effect positioned:NSWindowBelow relativeTo:qtView]`, con
   `autoresizingMask` ancho y alto. Para ventanas sin marco (Inicio, popups) además
   `window.opaque = NO`, `window.backgroundColor = NSColor.clearColor`, `window.hasShadow = YES`
   (la sombra e3 del sistema sustituye a la dibujada) y `effect.wantsLayer = YES`,
   `effect.layer.cornerRadius = cornerRadius`, `effect.layer.masksToBounds = YES`.
3. La barra lateral usa una región (`QRect(0,0,220,height)`) que `updateRegion` actualiza en el
   `resizeEvent`. El contenido de la barra lateral se pinta sin fondo.
4. `useUnifiedTitleBar`: `styleMask |= NSWindowStyleMaskFullSizeContentView`,
   `titlebarAppearsTransparent = YES`, `titleVisibility = NSWindowTitleHidden`. Los semáforos quedan donde
   están; la barra lateral y el contenido pintan debajo y los widgets de la cabecera dejan 28 px (alto de la
   barra) libres arriba a la izquierda (78 px de ancho para los botones).
5. Si falla algo (Qt cambia de vista, versión sin la constante), `applyMaterial` devuelve -1 y el widget usa la
   alternativa sólida; nunca se queda sin fondo.

Efectos de máscara: el desenfoque no se anima en Qt; «materializar» al abrir Inicio se aproxima animando la
opacidad del contenedor y la escala (3.6), y la opacidad del efecto con `effect.animator.alphaValue`.

### 2.3 Transparencia reducida y alternativa sólida

Cada widget con material pregunta a `FupTheme::reduceTransparency()`: macOS por `mac_effects`, Windows
por la clave `EnableTransparency` de `HKCU\...\Themes\Personalize` (0 = sin transparencia), Linux nunca (se
trata siempre como sólido). Si es verdadero, o si `applyMaterial` falló, o con alto contraste: se llama a
`removeMaterial` y el widget pinta `secondaryBackground` (o `sidebarFallback`) opaco con su línea fina y su
sombra. Se reevalúa en tiempo de ejecución con `observeAccessibility` (macOS) y al recibir `QEvent::StyleChange`.

### 2.4 Borde de desplazamiento en vez de líneas duras

`FupScrollArea` (sustituye al `QScrollArea` de la rejilla y de las listas): una máscara de degradado de 16 px
en el borde superior (y el inferior si hay más contenido) que atenúa el contenido contra la barra de
herramientas, visible solo cuando el contenido está desplazado. Sin línea dura de 1 px bajo cabeceras que
flotan. La barra de desplazamiento es de superposición (macOS nativa; Windows y Linux, QSS de 8 px de ancho,
asa `label` al 30 % redondeada, sin flechas, visible al desplazar y 1 s después).

## 3. Movimiento

### 3.1 Principios aplicados a Qt

- Respuesta: el estado de pulsación se pinta en el mismo fotograma que `mousePressEvent` (se llama a
  `repaint()`, no `update()`). Nada espera a un temporizador para mostrar que algo se ha tocado.
- Interrumpible: toda animación parte del valor y la velocidad actuales. Volver a pedir un destino durante una
  animación nunca la reinicia desde cero ni hace saltar.
- Comportamiento antes que curvas: resortes, no duración y easing. Duración solo en fundidos de movimiento
  reducido.
- Entrada y salida por el mismo camino: lo que entra por arriba sale por arriba; lo que se abre desde un
  punto se cierra hacia ese punto.
- Fundir y desplazar poco: los cambios de página se desplazan 80 px, no el ancho entero.
- Sin bucles lentos (cerca de 0,2 Hz) ni fondos que se muevan a pantalla completa.

### 3.2 Resortes

Parámetros: `damping` (razón de amortiguamiento, 1,0 = crítico) y `response` (segundos, periodo del resorte
sin amortiguar). Masa 1; rigidez `k = (2π / response)²`; amortiguamiento `c = 4π · damping / response`.

| Nombre | damping | response | Uso |
|---|---|---|---|
| default | 1,0 | 0,35 s | casi todo: hover, interruptor, segmentado, cambio de página, filas, tarjeta |
| sheet | 0,8 | 0,30 s | hojas, popups, toast, Inicio, inspector del Centro de control (un pequeño rebote acompaña al gesto) |
| press | 1,0 | 0,25 s | volver de la pulsación (0,97 a 1,0) |
| micro | 0,6 | 0,30 s | confirmaciones (insignia de éxito, pulso del icono) |

### 3.3 API de `SpringAnimation` (`app/ui/spring_animation.h`)

```cpp
struct Spring { qreal damping = 1.0; qreal response = 0.35; };
namespace springs { constexpr Spring Default{1.0, 0.35}, Sheet{0.8, 0.30}, Press{1.0, 0.25}, Micro{0.6, 0.30}; }

class SpringAnimation : public QObject {
    Q_OBJECT
public:
    explicit SpringAnimation(QObject *parent = nullptr, Spring spring = springs::Default);
    qreal value() const;
    qreal velocity() const;
    qreal target() const;
    bool  isRunning() const;
    void  setSpring(Spring s);
    void  setValue(qreal v);                          // salto: detiene y pone velocidad 0
    void  animateTo(qreal target);                    // parte del valor y la velocidad ACTUALES
    void  animateTo(qreal target, qreal velocity);    // entrega de velocidad (de un arrastre)
    void  stop();                                     // se queda donde está, velocidad 0
signals:
    void  valueChanged(qreal value);
    void  finished();
};
// Compuestos: SpringPoint (2), SpringRect (4), SpringColor (4 canales). Misma API con QPointF, QRectF, QColor.
```

Implementación:

- Un reloj compartido, `FupClock` (singleton), con un `QTimer` de tipo `Qt::PreciseTimer` cuyo intervalo es
  `1000 / QScreen::refreshRate()` (60 si la tasa es desconocida; se actualiza al cambiar de pantalla). Solo
  corre mientras haya algún resorte activo; con cero resortes está parado. `FupClock::tick(dt)` avanza todos.
- Integración: por cada paso `dt` real (limitado a 1/30 s para no explotar tras una pausa) se subdivide en
  pasos fijos de 1/240 s con integrador semi-implícito (`v += (-k·(x - target) - c·v)·h; x += v·h`). Es estable
  para el rango de parámetros usados y es independiente de la tasa de refresco.
- Reposo: cuando `|x - target| < 0,001 · max(1, |target - inicio|)` y `|v| < 0,01`, se fija `x = target`,
  `v = 0` y se emite `finished()`.
- Movimiento reducido: si `FupTheme::reducedMotion()` es verdadero, `animateTo` no usa resorte: usa un
  `QVariantAnimation` de 150 ms lineal (`QEasingCurve::OutCubic` no; lineal, para un fundido limpio) sobre el
  valor, y los desplazamientos y escalas se aplican directos (sin transición) mientras que la opacidad y el
  color sí se funden. `FupTheme::reducedMotion()` combina `popup_style::reducedMotion("auto")`, que ya lee el
  ajuste del sistema, con `mac_effects::reduceMotion()` en macOS (el archivo `popup_style_mac.cpp` actual lo lee
  del dominio de preferencias; se sustituye por la llamada directa a
  `NSWorkspace.accessibilityDisplayShouldReduceMotion` y se retira) y el ajuste «Reducir movimiento» de FUP
  (`ui/reducedMotion`: auto, sí, no).
- Un `SpringAnimation` pertenece a un widget (su padre); se detiene en el destructor y no mantiene punteros
  colgantes (`QPointer` en lambdas).
- Hilo: solo el hilo de la interfaz.

### 3.4 Pulsación, hover y foco

- Pulsación: al `mousePress` se pone `scale = 0,97` de inmediato (`setValue`) y se repinta en el acto; al
  soltar o salir con el ratón se anima a 1,0 con `press`. La escala se aplica con `QTransform` alrededor del
  centro del widget en `paintEvent`. Con teclado (Espacio o Intro), la misma animación.
- Hover: relleno que sube de 0 a su nivel con `default`; entra rápido (el ratón ya está encima) y la salida
  usa el mismo resorte. No hay retardo.
- Foco de teclado: anillo de foco, visible solo con motivo de foco `TabFocusReason`, `BacktabFocusReason` o
  `ShortcutFocusReason`, nunca con clic. Anillo de 3 px, `accent` al 50 %, a 1 px de separación del borde del
  control y con el mismo radio más 4; aparece con un fundido de 100 ms (en reducido, sin fundido).
- Deshabilitado: opacidad 0,4 del control entero, sin hover ni pulsación.

### 3.5 Transiciones de página (onboarding y cualquier `FupStack`)

`FupStack` (sustituye a `QStackedWidget` donde haya transición): al cambiar de página, la saliente se desplaza
-80 px en x y se funde de 1 a 0; la entrante parte de +80 px y se funde de 0 a 1; los dos con un único
`SpringAnimation` de 0 a 1 (`default`) que gobierna ambas (`t` 0 a 1: saliente `x = -80t`, `α = 1 - t`;
entrante `x = 80(1 - t)`, `α = t`). Hacia atrás los signos se invierten. Si se pulsa de nuevo antes de que
acabe, `animateTo` cambia de destino sin saltar. El contenido de texto se funde un poco más tarde que el
desplazamiento (la opacidad usa `t²` en la entrante) para que no se lean dos textos a la vez. Movimiento
reducido: fundido cruzado de 150 ms, sin desplazamiento.

### 3.6 Apertura y cierre de superficies flotantes

| Superficie | Entrada | Salida | Resorte |
|---|---|---|---|
| Hoja (alerta) | baja desde el borde superior de la ventana 100 % de su alto a su sitio, el padre se atenúa (scrim 25 %, oscuro 45 %) | sube por el mismo camino | sheet |
| Toast | sube 24 px desde su sitio y aparece | baja 24 px y se desvanece | sheet |
| Popups de notificación | entran 24 px desde su borde de pantalla con fundido | salen hacia el mismo borde | sheet |
| Inicio, Cuadrícula grande | escala 0,94 a 1 y opacidad 0 a 1 con origen en el punto de anclaje (icono de la bandeja o del Dock si se conoce; si no, el puntero) | escala 1 a 0,96, opacidad 1 a 0, mismo origen, 180 ms de resorte con `damping 1,0 response 0,25` | sheet |
| Inicio, Menú compacto y Lista | desplazamiento 12 px desde el borde anclado más escala 0,96 a 1 y opacidad | inverso | sheet |
| Inspector del Centro de control | entra por la derecha (ancho 0 a 320 con la rejilla reordenándose) | sale por la derecha | default |
| Cambio de selección en lista | sin animación de contenido; solo el resalte se desplaza (segmentado y barra lateral: el pulgar viaja con el resorte) | | default |

Las superficies grandes se atenúan mientras se desplazan mucho y vuelven a opacidad plena al asentarse; nunca
se anima un fondo a pantalla completa.

### 3.7 Retroalimentación multimodal

Háptica y sonido solo en momentos con significado (teléfono detectado, instalación completada, error
irrecuperable) y a la vez que la animación (mismo fotograma). Háptica: `mac_effects::hapticLevelChange()`
cuando el dedo está en el trackpad (si no, no hace nada); en Windows y Linux solo la micro-animación visual
(pulso de escala 1,0 a 1,06 a 1,0 con `micro`, más un anillo que se expande y se desvanece). Sin sonidos
propios en esta fase (los del sistema de notificaciones ya existen).

## 4. Catálogo de componentes

Todos viven en `app/ui/`, derivan de `QWidget`, pintan en `paintEvent`, exponen `accessibleName`,
`accessibleDescription` y rol de accesibilidad correcto (`QAccessible::Button`, `CheckBox`, `PageTab`...),
respetan `setEnabled`, foco de teclado y tema. Estados comunes: reposo, hover, pulsado, enfocado (anillo),
deshabilitado.

### 4.1 Botones (`FupButton`)

| Variante | Altura y radio | Reposo | Hover | Pulsado | Deshabilitado |
|---|---|---|---|---|---|
| Primario | 32, radio 10 (onboarding: 44, píldora, mínimo 140 de ancho) | relleno `accent` (claro `accent.darker(112)`), texto `onColor`, headline | relleno un 6 % más claro | escala 0,97 y relleno un 10 % más oscuro | 0,4 de opacidad |
| Secundario | 32, radio 10 | relleno `fill`, texto `label`, headline | `fillHover` | `fillPressed` y 0,97 | 0,4 |
| Terciario | 28, sin relleno | texto `accentText`, headline | relleno `tint(accent)` | `fill` y 0,97 | 0,4 |
| Destructivo | igual que secundario | relleno `fill`, texto `danger` | `tint(danger)` | `fillPressed` y 0,97 | 0,4 |
| Destructivo de confirmación | igual que primario | relleno `danger`, texto blanco | 6 % más claro | 0,97 | 0,4 |

Padding horizontal 16 (12 en 28 de alto). Icono opcional de 16 a la izquierda, separación 6. Un solo primario
visible por vista. El botón por defecto de un diálogo es el primario y responde a Intro. Tooltip con el
nombre completo si el texto se elide.

```
 Primario        Secundario      Terciario       Destructivo
 [  Continuar  ] [  Cancelar  ]    Detalles      [  Quitar  ]
```

### 4.2 Interruptor, control segmentado y campos

- `FupToggle`: 38 x 22, pista píldora (apagado `label` al 16 %, encendido `success` si es un ajuste de estado
  o `accent` por defecto), pulgar blanco de 18 con sombra e1; el pulgar viaja con `default` (el clic mueve
  el valor, no espera). Hover: pista +4 % de relleno. Pulsado: el pulgar se alarga 4 px (22 de ancho) mientras
  se mantiene. Foco: anillo alrededor de la pista. Espacio alterna. Rol `CheckBox`.
- `FupSegmented`: altura 28, pista radio 8 `fill`, pulgar radio 6 `secondaryBackground` con sombra e1 que se
  desplaza con `default` bajo el texto elegido; textos headline, el elegido en `label`, el resto en
  `secondaryLabel`. Flechas izquierda y derecha cambian; Tab entra y sale. Hasta 4 segmentos; más, se usa lista.

```
 [ Cuadrícula |  Menú  |  Lista ]     (pulgar bajo "Menú": caja blanca, sombra suave)
```

- `FupSearchField`: altura 28, radio 8, `fill`; lupa de 14 `secondaryLabel` a 8 del borde, texto body, marcador
  `tertiaryLabel`, botón de borrar (x en círculo, 14) cuando hay texto; foco: anillo 3 px `accent` al 50 % y
  fondo `secondaryBackground`; `Esc` borra, `Cmd/Ctrl+F` enfoca. Ancho 240 en barras de herramientas.
- `FupTextField` (rutas, nombre): igual que el campo de búsqueda sin lupa, altura 28, texto plano.

### 4.3 Barra lateral, tarjeta, cabecera de sección

- `FupListRow` (fila de barra lateral y de lista): altura 32 (44 en formularios), margen interior 8 a los lados
  y 8 de sangría al borde, radio 8. Reposo transparente; hover `fill`; seleccionada con ventana activa
  `accent` y texto/icono blancos (en material: `accent` al 100 %), con ventana inactiva `label` al 12 % y
  texto normal; pulsada 0,97 y `fillPressed`. Icono de 20 a la izquierda (teñido), texto headline o body,
  elemento final opcional (badge, chevron). Foco: anillo.
- `FupCard`: fondo `secondaryBackground`, radio 14, línea fina de borde, sombra e1; relleno interior 16;
  versión «pulsable» (`clickable`) con hover (`fill` encima, 6 %) y pulsación 0,97; versión de grupo
  (formularios): filas de 44 separadas por línea fina con 16 de sangría y sin sombra.
- `FupSectionHeader`: texto callout semibold `secondaryLabel`, 8 de relleno inferior, 24 de superior, sin
  mayúsculas ni línea.

```
 Sección                               (callout semibold, secondaryLabel)
 +-----------------------------------------------------+
 | Etiqueta                                  [control]  |   fila de 44
 |-----------------------------------------------------|   línea fina con 16 de sangría
 | Etiqueta                                  [control]  |
 +-----------------------------------------------------+
 Texto de pie explicativo               (caption, secondaryLabel)
```

### 4.4 Badge, progreso, anillo

- `FupBadge`: altura 18, píldora, relleno `tint(c)`, texto caption semibold en `c` (`accentText` para acento),
  glifo opcional de 12 a la izquierda; variante punto: círculo de 8 más texto. Siempre texto o glifo, nunca
  solo color.
- `FupProgressBar`: altura 4, radio 2, pista `label` al 10 %, relleno `accent`; el valor cambia con `default`
  (nunca salta). Indeterminada: cápsula del 30 % del ancho que se desplaza de izquierda a derecha en 1,4 s
  con aceleración y frenado, en bucle; movimiento reducido: fundido de opacidad 0,35 a 1 cada 1,2 s.
- `FupProgressRing`: diámetros 20 (filas), 32 (listas), 64 (héroe); trazo 2,5 / 3 / 4, extremos redondos,
  empieza arriba (-90°) y avanza en sentido horario; pista `label` al 10 %, arco `accent`; el valor cambia con
  `default`. Indeterminado: arco del 25 % que gira una vuelta por segundo (lineal); movimiento reducido:
  anillo fijo con opacidad que respira 0,4 a 1. Completado: el arco llega a 100 %, el trazo pasa a `success`
  con un fundido de 150 ms y una marca de verificación se dibuja sola (trazo de 0 a 100 % en 0,35 s con el
  truco de `dashPattern` y `dashOffset`) mientras el anillo hace un pulso de escala con `micro`. Con texto de
  porcentaje en el centro en el tamaño 64 (cifras en celdas fijas).

### 4.5 Toast, banner, fila de estado, estado vacío

- `FupToast`: ventana `Qt::ToolTip` o `Qt::Tool` sin marco, 360 de ancho como máximo (se ajusta al texto,
  mínimo 220), radio 14, material HUD/Popover (alternativa sólida), sombra e2, relleno 12 x 16, icono de 20 a
  la izquierda, texto body (una o dos líneas con elipsis), botón terciario opcional a la derecha. Se coloca
  centrado, 16 por encima del borde inferior de la ventana propietaria (o de la pantalla si no hay ventana).
  Dura 4 s (confirmaciones) u 8 s (errores) y pausa mientras el puntero está encima. Cola de un toast a la
  vez; un toast nuevo sustituye al anterior (el viejo sale por su camino y el nuevo entra). `accessibleName`
  con el texto y alerta de accesibilidad al aparecer.
- `FupBanner`: franja dentro de la vista, ancho completo, radio 10, relleno `tint(c)`, icono de 20 en `c`,
  título headline, detalle callout, acción terciaria a la derecha, 12 de relleno. Entra y sale con altura
  animada (`default`).
- `FupStatusRow`: altura 56 (64 en el onboarding), icono de 20 dentro de un círculo de 36 con `tint(c)`,
  título headline, detalle callout `secondaryLabel` (una línea con elipsis, completo en el tooltip) y acción
  final (botón terciario, anillo, chevron o marca). Su estado cambia con un fundido cruzado de 150 ms del
  icono y el detalle y la altura se anima con `default` si aparece una línea de error.

```
 +--------------------------------------------------------------+
 | (o)  adb                                         [ Descargar ]|
 |      Habla con el teléfono por USB                           |
 +--------------------------------------------------------------+
```

- `FupEmptyState`: centrado en vertical y horizontal; glifo de 48 `tertiaryLabel` (o ilustración), título
  title semibold, texto callout `secondaryLabel` de 360 de ancho máximo, hasta dos botones (primario y
  terciario) a 16 y 8 de separación. Entra con fundido de 150 ms y 8 px de subida.

### 4.6 Hoja, tooltip

- `FupSheet` (alerta y confirmación, sustituye a `QMessageBox`): se presenta unida a una ventana (cae desde
  su borde superior) o, si no hay ventana visible (por ejemplo, salir desde la bandeja), como panel centrado
  sin marco con la misma apariencia. Ancho 400, radio 14, relleno 24, sombra e3, material Sheet; icono de 56 o
  glifo, título title semibold, texto body `secondaryLabel`, botones apilados alineados a la derecha (32
  de alto, 8 de separación): el primario a la derecha. Intro activa el botón por defecto; Esc cancela; el foco
  queda atrapado dentro y vuelve al control anterior al cerrar. El padre se atenúa con un velo (negro al 25 %,
  en oscuro al 45 %). `accessibleName` = título y rol `AlertMessage`.

```
 +------------------------------------------+
 |  [icono 56]                              |
 |  ¿Salir de FUP?                          |
 |  Se cerrarán las ventanas del teléfono   |
 |  y dejarás de recibir sus notificaciones.|
 |                                          |
 |               [ Cancelar ]  [   Salir  ] |
 +------------------------------------------+
```

- `FupTooltip` (sustituye a `QToolTip` mediante filtro de eventos de aplicación): retardo 600 ms (0 si ya hay
  uno visible hace menos de 1 s), radio 8, material HUD, caption, relleno 6 x 10, desplazamiento 12 px bajo el
  cursor, texto plano, máximo 280 de ancho. Aparece con fundido de 100 ms; no aparece con el teclado en
  macOS (allí el nombre lo lee VoiceOver).

### 4.7 Iconos

Reglas:

- Monocromo, de plantilla: un SVG sin colores propios (relleno y trazo `currentColor` o negro), teñido en
  ejecución con el token que toque (`label`, `secondaryLabel`, `accent`, `onColor`...). `FupIcon::pixmap(name,
  size, color, dpr)`: renderiza con `QSvgRenderer` a `size x dpr`, aplica `CompositionMode_SourceIn` con el color y
  cachea por (nombre, tamaño, color, dpr). Nunca se carga un PNG de color para un icono de interfaz.
- Rejilla de 24 px con 2 px de zona de seguridad (área activa 20 x 20). Trazo de 1,75 px, extremos y uniones
  redondos, esquinas de 2 px; formas de contorno por defecto y rellenas solo para estados (punto, marca activa).
  Se usa a 20 (filas, botones) y 24 (barras de herramientas y pestañas); a 16 (badges) con las variantes
  `-sm` (trazo de 2 px a 16) solo donde se indica. Alineados a píxel físico al pintar.
- Los iconos de apps del teléfono y los del dispositivo no son iconos de plantilla: se muestran a color en un
  cuadrado redondeado.
- Fuente de iconos para lanzadores nativos y de dispositivo: toda imagen que se convierta (PNG a `.icns`,
  `.ico`, PNG de `.desktop`, icono de Dock o de ventana) se rellena antes a cuadrado, con fondo transparente y la imagen
  centrada sin estirar ni recortar. Motivo: el error reportado de un PNG no cuadrado que se veía estirado en el
  icono del Dock. Regla de código: una función `padToSquare(QImage)` (lado = máximo del ancho y del alto; con
  un margen del 8 % para los iconos de lanzador) es el único camino hacia `sips` / `iconutil` /
  escritor de `.ico`; las fuentes de menos de 512 px se amplían con interpolación suave a 1024 antes de generar
  el `.icns`. Para las imágenes elegidas por el usuario en el Centro de control (8.3 de
  `design_desktop_ui.md`) se mantiene el recorte central a cuadrado, que es lo que el usuario espera de una foto;
  el relleno vale para iconos de apps, que son logotipos.

Lista de iconos SVG (24 x 24, contorno, trazo 1,75; un archivo por icono en `app/ui/icons/<nombre>.svg`):

| Nombre | Descripción |
|---|---|
| phone | teléfono vertical, esquinas de 4, pequeña muesca de altavoz arriba |
| tablet | tableta horizontal, esquinas de 3, botón circular a un lado |
| foldable | teléfono plegable abierto: dos paneles unidos por una bisagra vertical central |
| laptop | portátil: pantalla redondeada y base trapezoidal fina |
| usb-cable | enchufe USB con tres símbolos (círculo, cuadrado, triángulo) sobre un tronco |
| wifi | tres arcos y un punto |
| wifi-off | wifi tachado con una barra diagonal |
| link | dos eslabones de cadena en diagonal |
| check | marca de verificación simple |
| check-circle | círculo con marca dentro |
| x | dos líneas cruzadas |
| x-circle | círculo con equis |
| alert | triángulo con signo de exclamación |
| info | círculo con «i» |
| chevron-right | chevrón de 6 x 10 apuntando a la derecha |
| chevron-down | chevrón apuntando abajo |
| search | lupa |
| gear | engranaje de 8 dientes |
| sliders | tres líneas con perillas |
| refresh | dos flechas curvas en círculo |
| download | flecha hacia abajo sobre una bandeja |
| cloud-off | nube con una barra diagonal (sin conexión) |
| bell | campana |
| bell-off | campana con barra diagonal |
| call-answer | auricular clásico |
| call-end | auricular girado 135° (colgar) |
| battery | batería horizontal con polo y relleno parcial |
| grid | 3 x 3 cuadrados redondeados |
| list | tres filas con punto y línea |
| menu-compact | panel con fila de teselas arriba y lista abajo (estilo de Inicio) |
| pin | chincheta inclinada |
| pin-off | chincheta con barra diagonal |
| copy | dos hojas superpuestas |
| trash | papelera con tapa |
| pencil | lápiz diagonal |
| shield | escudo con marca (firma comprobada) |
| home | casa simple con puerta |
| plus | cruz |
| minus | línea |
| external-link | cuadrado con flecha saliendo arriba a la derecha |
| dock | rectángulo con barra inferior y tres puntos (el Dock) |
| launcher-add | ventana con signo más en la esquina |
| app-window | ventana con barra de título y tres puntos |
| wrench | llave inglesa |
| keyboard-return | flecha de retorno de carro |
| sparkles | estrella de cuatro puntas con dos pequeñas (opcional, pantalla Listo) |

Ilustraciones del onboarding: no son SVG; se dibujan en código (5.2) para poder animarlas y teñirlas con la
paleta.

## 5. El onboarding

Experiencia de primera impresión. Se trata como el Asistente de Configuración o la bienvenida de un producto
de Apple: una ventana propia, una cosa por pantalla, una acción clara, nada de interfaz de instalador.
Sustituye a `QWizard` y a las secciones 1.2 a 1.5 de `design_desktop_ui.md` en lo visual; conserva su lógica
(detección real del estado, reglas de «Siguiente», comportamiento sin conexión, ids de `tool.*`).

### 5.1 Ventana y estructura

- Clase `OnboardingWindow : QWidget` (no `QDialog`), 760 x 560 fijos, centrada, no redimensionable.
  macOS: `useUnifiedTitleBar(window, true)` y `setTrafficLightsVisible(minimize=false, zoom=false)`: se ven
  solo el semáforo de cerrar (cierra con la hoja «¿Salir de la configuración?»). Windows y Linux: barra de
  título nativa con el texto «FUP» (accesibilidad y gestores de ventanas), el contenido sigue siendo propio.
- Fondo: `background`, con un degradado radial muy suave en la parte superior (centro en (380, 120), radio
  360, `accent` al 7 % en claro y al 10 % en oscuro hacia transparente). Sin imágenes.
- Áreas (coordenadas lógicas dentro de 760 x 560):

```
 y=0    +----------------------------------------------------------------+
        | (semáforo, 28 libres en macOS)                                 |
 y=28   |                                                                |
        |                  ESCENARIO (ilustración)                       |
        |                  760 x 232  (y 28 a 260)                       |
 y=260  |                                                                |
        |        Título (displayTitle, centrado)  y 268 a 316            |
        |        Frase (lead, secundario, 460 de ancho) y 324 a 384      |
 y=392  |        CONTENIDO propio de la página (hasta 96 de alto)        |
        |                                                                |
 y=488  |----------------------------------------------------------------|
        |  [Atrás]            ● ○ ○ ○ ○            [   Continuar   ]     |
 y=560  +----------------------------------------------------------------+
        barra inferior: 72 de alto, sin línea, relleno lateral 32
```

  Las páginas con más contenido (Herramientas, Teléfono, App y permisos) reducen el escenario a 160 de alto
  (y 28 a 188) con una animación de `default` y llevan el título en `title` (20 pt) alineado a la izquierda
  del contenido, para ganar sitio; Bienvenida y Listo usan el escenario completo y el título grande.
- Indicador de pasos: cinco puntos de 8 con 12 de separación centrados en la barra inferior; el actual es
  `label`, los demás `label` al 20 %; el paso hecho es `label` al 50 %. El cambio de punto es un resorte
  (el punto activo se estira y se mueve). No son clicables (no se salta pasos sin completarlos), pero tienen
  `accessibleName` «Paso %1 de %2: %3».
- Barra inferior: «Atrás» terciario a la izquierda (oculto en Bienvenida; ahí el hueco lo ocupa «Ahora no»,
  también terciario), el primario a la derecha. En Bienvenida y en Listo el primario va centrado bajo la
  frase (y 420) y la barra inferior solo lleva los puntos; es la única acción prominente.
- Teclado: Intro = acción primaria (si está habilitada); Esc = abrir la hoja «¿Salir de la configuración?»
  (si ya está abierta, la cierra); flecha izquierda o Cmd/Ctrl+`[` = Atrás; flecha derecha o Cmd/Ctrl+`]` =
  Continuar (solo si está habilitado); Tab recorre los controles de la página y los botones; Espacio activa
  el enfocado. Todo control tiene `accessibleName`; al cambiar de página se anuncia «Paso %1 de %2: %3» y el
  foco va al título (rol `Heading`) y de ahí al primer control.
- Estado: el onboarding detecta el estado real al entrar a cada página (herramientas ya instaladas, teléfono ya
  emparejado) y puede abrirse desde Ayuda en cualquier página; si todo está listo, salta a Listo.

### 5.2 El escenario (ilustración persistente)

Un solo widget, `OnboardingStage`, dibujado con `QPainter` (sin imágenes), persiste entre páginas; cada
página solo cambia su estado objetivo y los elementos se mueven con resortes (`default`) hacia él. Elementos,
con medidas para el escenario completo (232 de alto; a 160 de alto todo se escala 0,7 alrededor del centro):

- Portátil (izquierda): pantalla 168 x 108, radio 10, relleno `secondaryBackground`, trazo `label` al 55 % de
  2 px; marco interior de 6; base 208 x 9 con radio 4,5 a 2 px bajo la pantalla; sombra e1. En la pantalla,
  una barra de título de 10 con tres puntos de 4 (`tertiaryLabel`) y tres líneas de «contenido» (barras de 6 de
  alto y radio 3 en `fill`) que sugieren apps.
- Teléfono (derecha): 58 x 118, radio 14, relleno `secondaryBackground`, trazo `label` al 55 % de 2 px,
  pantalla con 5 de marco y radio 10, isla de cámara de 12 x 4 en la parte alta. Pantalla: rejilla de 3 x 4
  puntos redondeados de 10 con alfas diferentes (apps).
- Línea de conexión: una curva suave de Bézier entre el borde derecho del portátil y el izquierdo del teléfono
  (que se curva hacia arriba 24 px en el centro), trazo de 2 px. Estados: `none` (puntos de 2 con
  separación 6, `label` al 25 %); `linking` (trazo continuo `accent` al 35 % y un pulso que viaja una vez);
  `connected` (trazo `accent` al 35 % y un pulso: segmento de 28 px con degradado de `accent` al 90 % a
  transparente, que recorre la curva de izquierda a derecha en 1,6 s con aceleración y frenado y se repite cada
  2,4 s; con movimiento reducido el pulso no viaja: la línea queda `accent` al 60 % fija). El pulso es un
  segmento de la curva (`QPainterPath::percentAtLength`, `pointAtPercent`, `QPainterPathStroker` o varios
  segmentos con alfa decreciente).
- Insignias: círculo de 28 en la esquina superior derecha del teléfono (sobresale 8): `success` con marca que
  se dibuja sola (4.4); `warning` con exclamación; `accent` con descarga (flecha que cae y se repite una vez); el
  cambio de insignia escala de 0 a 1 con `micro`.
- Destello de éxito: un anillo de 1 px `success` al 60 % que se expande de 1 a 1,5 y se desvanece en 0,5 s
  alrededor del teléfono, a la vez que el pulso de escala 1,0 a 1,06 a 1,0 del teléfono (`micro`) y la
  háptica. Una vez por evento.

Estados del escenario por página:

| Página | Portátil | Teléfono | Línea | Insignia |
|---|---|---|---|---|
| Bienvenida | centro-izquierda, tamaño 100 %, las barras de contenido aparecen de una en una (fundido de 0,2 s, retardo 80 ms) | centro-derecha, 100 %, apps en la pantalla | `none` en reposo y, tras 1,0 s, `connected` una sola vez (el pulso viaja una vez y la línea queda `accent` al 35 %) | ninguna |
| Herramientas | 100 %, una insignia de descarga sobre la pantalla (28, esquina) mientras haya descargas; cambia a verificación | atenuado al 60 % | `none` | en el portátil: descarga, luego marca |
| Teléfono | 80 %, se desplaza a la izquierda | 130 %, se desplaza al centro-derecha; la pantalla muestra, en bucle lento de pasos, los tres pasos (3 líneas que se iluminan una a una cada 2,5 s: «Ajustes», «Opciones de desarrollador», «Depuración USB» con un interruptor que se enciende) | `none` sin teléfono; `linking` si se detecta sin autorizar; `connected` al autorizar | `warning` en espera de autorización; `success` al detectar |
| App y permisos | 80 % | 130 %, la pantalla muestra el icono de FUP en un cuadrado redondeado que aparece con un resorte `micro` al instalarse y una campana que se enciende al dar permiso | `connected` con pulso continuo cada 2,4 s | marca al terminar cada subpaso (una por vez) |
| Listo | 100 %, la pantalla muestra una rejilla de apps y una ventana pequeña flotando | 100 % | `connected` con un pulso | `success` grande (el anillo de 64 con la marca dibujándose) |

El escenario es decorativo: su `accessibleName` vacío y `accessibleDescription` corto («Ilustración: un teléfono
y un portátil conectados»). Nada de información esencial vive solo en él.

### 5.3 Primeros 10 segundos

Principio: ningún fotograma vacío y ninguna espera visible por la detección.

| t | Qué ocurre |
|---|---|
| 0 ms | `OnboardingWindow` se construye y se muestra, antes de cualquier detección. Aparece con escala 0,96 a 1 y opacidad 0 a 1 (`sheet`, ~300 ms); en reducido, fundido de 150 ms |
| 0 a 150 ms | el escenario dibuja ya portátil, teléfono y línea en reposo; el título y la frase se funden con un retraso de 60 ms |
| 100 ms | en segundo plano se lanza la detección de herramientas (`adb version`, `scrcpy --version` en procesos con tiempo límite de 3 s cada uno) y la lectura del manifiesto incrustado. No se ve nada de esto en Bienvenida |
| 1,0 s | el pulso viaja una vez por la línea (el producto «se conecta») |
| 3 s | detección terminada; el resultado queda en caché para la página Herramientas |
| Al pulsar «Empezar» antes de que acabe | la página Herramientas se muestra con las tres filas en estado «Comprobando...» (anillo indeterminado de 20 y texto `tool.state.checking`); cada fila pasa a su estado real en cuanto llega (fundido cruzado de 150 ms). Tiempo límite de 3 s por fila; si se agota, la fila pasa a «No encontrado» con la nota «Tarda más de lo normal» (`ob.tools.slow`) y el botón «Descargar» |
| 0 a 10 s sin pulsar nada | el escenario no se queda congelado: tras el pulso, una respiración de opacidad del teléfono muy leve (1 a 0,96 cada 5 s) y nada más; sin bucles llamativos |

### 5.4 Página 1: Bienvenida

```
+--------------------------------------------------------------------+
|  ● ● ●                                                              |
|                                                                    |
|        .--------------------.                  .----.              |
|        |  ▪ ▪ ▪             |   ~~~~~~~~~~~~   | ▫▫▫ |              |
|        |  ▬▬▬▬▬▬  ▬▬▬▬     |   ~~ pulso ~~>   | ▫▫▫ |              |
|        |  ▬▬▬▬▬▬▬▬▬▬        |                  | ▫▫▫ |              |
|        '--------------------'                  '----'              |
|        '====================='                                      |
|                                                                    |
|                       Bienvenido a FUP                             |
|        Tu teléfono Android, integrado con tu escritorio:           |
|        notificaciones, llamadas y apps en sus propias ventanas.    |
|                                                                    |
|                        [   Empezar   ]                             |
|              Tarda unos minutos. Puedes parar cuando quieras.      |
|                                                                    |
|                           ● ○ ○ ○ ○                                |
+--------------------------------------------------------------------+
```

- Título `ob.welcome.title` (displayTitle, centrado). Frase `ob.welcome.body` (lead, `secondaryLabel`, 460 de
  ancho, centrada). Primario «Empezar» (44, píldora, 160 de ancho). Bajo él, `ob.welcome.hint` (caption,
  `tertiaryLabel`). «Ahora no» como terciario en la esquina inferior izquierda.
- Entrada: título, frase y botón se funden y suben 8 px con 60 ms de escalonado (título, frase, botón).
- Errores: ninguno posible en esta página.

### 5.5 Página 2: Herramientas

```
+--------------------------------------------------------------------+
|     [escenario compacto 160]  portátil con insignia de descarga     |
|                                                                    |
|  Instalemos lo necesario                                           |
|  FUP usa herramientas de apoyo para hablar con tu teléfono.   |
|  Las descargamos por ti y comprobamos cada archivo antes de        |
|  instalarlo.                                                       |
|                                                                    |
|  +--------------------------------------------------------------+  |
|  | (⚙)  adb                                        (82 %)  ✕    |  |
|  |      Habla con el teléfono por USB · Descargando 12,3 de 29 MB|  |
|  |--------------------------------------------------------------|  |
|  | (🖥)  scrcpy                                    ✓ Instalado   |  |
|  |      Muestra las apps en tu pantalla · versión 5.1           |  |
|  |--------------------------------------------------------------|  |
|  | (📱)  Servidor de scrcpy                      [ Descargar ]   |  |
|  |      La parte que corre en el teléfono                       |  |
|  +--------------------------------------------------------------+  |
|                                                                    |
|  [Atrás]                    ● ● ○ ○ ○            [ Descargar todo ] |
+--------------------------------------------------------------------+
```

Los glifos de la maqueta son de plantilla (`wrench`, `laptop`, `phone`); en la implementación son iconos de
20 dentro de un círculo de 36 con `tint(accent)`.

- Contenedor: una `FupCard` de grupo, 560 de ancho, centrada (x 100 a 660), con tres `FupStatusRow` de 64.
- Contenido de cada fila (nombres e iconos: adb `wrench`, scrcpy `laptop`, servidor `phone`):
  - Detalle de dos partes separadas por « · »: descripción (`ob.tools.row.*.desc`) y estado (`tool.state.*`).
  - Acción final por estado (aprovecha los seis estados de `design_desktop_ui.md` 1.3):

| Estado | Icono de fila | Acción final | Notas |
|---|---|---|---|
| comprobando | anillo indeterminado de 20 | ninguna | máximo 3 s |
| not-found | círculo `tint(warning)` con `alert` | botón terciario «Descargar» | |
| found-system | círculo `tint(success)` con `check` | texto «En el sistema» (badge) y, en pasar el ratón, enlace «Usar la versión de FUP» | cuenta como listo |
| downloading | anillo de 20 determinado con el porcentaje a su izquierda (cifras en celdas fijas) | al pasar el ratón por el anillo se convierte en una x (cancelar); `accessibleName` «Cancelar la descarga de %1» | el detalle muestra «Descargando... %1 de %2»; luego «Comprobando la firma...» y «Instalando...»; el anillo pasa a indeterminado en esas dos |
| installed | círculo `tint(success)` con `check` que se dibuja al completar | badge «Instalado» (`success`) | |
| version-mismatch | círculo `tint(warning)` con `alert` | botón secundario «Descargar la versión correcta»; el detalle usa `tool.state.mismatch` | |
| error | círculo `tint(danger)` con `x-circle` | botón terciario «Reintentar» y chevron «Detalles» | la fila crece (resorte `default`) para mostrar el mensaje de error (`tool.err.*`) en `callout` `danger` y, abajo, el texto técnico plegable |

- Acción primaria única, que cambia de texto: «Descargar todo» (`tool.btn.all`) mientras falte algo; durante
  las descargas pasa a «Cancelar descargas» como secundario y el primario queda deshabilitado con el anillo
  de progreso general; cuando todo está listo se convierte en «Continuar» (fundido cruzado del texto de
  150 ms). Se descarga una herramienta tras otra (adb, servidor, cliente). Al completar la tercera, destello
  de éxito del escenario y háptica.
- Si el cliente es del sistema y no coincide con el servidor de FUP, la fila del cliente pasa a mismatch.
- Sin conexión: aparece un `FupBanner` de advertencia de ancho completo encima de la tarjeta (entra con altura
  animada): icono `cloud-off`, título `tool.offline.title`, detalle `tool.offline.body`, acción terciaria
  «Reintentar»; bajo la tarjeta, un enlace terciario `ob.tools.own` («Usar mis propias herramientas») que abre
  Ajustes > Avanzado. Las filas ya instaladas siguen en verde. El primario sigue en «Descargar todo».
- Firma incorrecta (SHA-256): la fila entra en error con `tool.err.hash` y «Reintentar». No se ofrece «instalar
  de todos modos». A la segunda falla seguida de la misma herramienta se añade `ob.tools.hash_twice`.
- Error de disco, red, extracción, plataforma y manifiesto: los textos de 2.4 de `design_desktop_ui.md`
  (`tool.err.*`) en la misma fila.
- Salir con descargas en curso: la hoja de salida avisa de que se cancelarán (`wiz.cancel.*`) y borra los
  archivos parciales.
- Primario habilitado solo con las tres filas listas. «Atrás» siempre disponible.
- Teclado: Tab recorre filas y acciones; Intro = acción primaria; Espacio activa «Descargar» enfocado.

### 5.6 Página 3: Teléfono

```
+--------------------------------------------------------------------+
|        .-------.                                                   |
|        | ▫▫▫   |  <-- ~~~pulso~~~--   (escenario compacto: teléfono  |
|        '-------'                      grande a la derecha)         |
|                                                                    |
|  Conecta tu teléfono                           +----------------+  |
|  Activa la depuración por USB y conecta        |  [phone]       |  |
|  el cable. FUP detecta el teléfono solo.       |  (pantalla con |  |
|                                                |  pasos que se  |  |
|  1  Abre Ajustes > Acerca del teléfono y       |  iluminan)     |  |
|     toca siete veces «Número de compilación».  |                |  |
|  2  Entra en Ajustes > Sistema > Opciones de   |                |  |
|     desarrollador y activa «Depuración por USB».|                |  |
|  3  Conecta el cable y toca «Permitir» en el   +----------------+  |
|     aviso del teléfono.                                            |
|  +--------------------------------------------------------------+  |
|  | (o) Buscando tu teléfono...                                  |  |
|  +--------------------------------------------------------------+  |
|  > ¿Tienes un Xiaomi, Redmi o POCO?                                |
|                                                                    |
|  [Atrás]    Lo haré después        ● ● ● ○ ○       [ Continuar ]   |
+--------------------------------------------------------------------+
```

- Composición: columna izquierda (x 56 a 456): título `ob.phone.title` (title), frase (lead), lista de tres
  pasos y fila de estado vivo; columna derecha (x 480 a 704): el escenario con el teléfono grande (130 %), cuya
  pantalla repasa los tres pasos (3 líneas que se iluminan una por una cada 2,5 s: «Ajustes», «Opciones de
  desarrollador» y «Depuración USB» con interruptor que se enciende; en movimiento reducido: las tres líneas
  visibles, sin animación).
- Pasos numerados: número en un círculo de 22 (`tint(accent)`, texto `accentText` headline), texto body con
  la ruta real de Ajustes entre comillas angulares; 12 de separación entre pasos. Los pasos 1 y 2 se
  tachan con un fundido a `tertiaryLabel` y una marca cuando el teléfono pasa a detectado (el 3 al estar
  autorizado).
- Fila de estado vivo (`FupStatusRow` de 56): tres estados, con fundido cruzado:
  - Buscando: anillo indeterminado, `ob.phone.searching`.
  - Esperando autorización (dispositivo `unauthorized`): icono `usb-cable`, texto `ob.phone.waiting_auth`;
    la línea de conexión pasa a `linking`.
  - Detectado y autorizado: círculo `success` con la marca que se dibuja sola, título `ob.phone.found` con el
    modelo (texto plano) y detalle `ob.phone.found.sub`; ocurre el destello de éxito y la háptica; el primario
    se habilita con un fundido de 150 ms.
  - Sin conexión (`offline`): icono `alert` `warning`, `ob.phone.offline`.
  - Linux sin permisos: `wiz.phone.dev.noperm`.
  - Varios teléfonos: la fila se convierte en una lista corta (cada uno con modelo y estado; el seleccionado con
    anillo de acento y marca) con el título `ob.phone.multi`.
- Ayuda automática: si pasan 20 s sin detectar nada, aparece bajo la fila (altura animada) un `FupBanner` con
  `ob.phone.help.title` y `ob.phone.help.body` (otro cable, pantalla desbloqueada, modo USB). Si el estado
  es `unauthorized` más de 15 s, se repite `ob.phone.waiting_auth` con mayor énfasis (el texto pasa a headline).
- Pista de Xiaomi: una línea plegable (`FupDisclosure`: chevron que gira 90° con `default`, texto
  `wiz.phone.xiaomi.title`) que, al abrirse, muestra `wiz.phone.xiaomi.body` en callout; abierta
  automáticamente si la instalación de la app (página siguiente) falla.
- «Lo haré después» (terciario, centrado a la izquierda de la barra inferior) salta a Listo con el paso marcado
  como pendiente. El primario «Continuar» exige teléfono detectado y autorizado.
- Errores y recuperación: ninguna acción puede dejar al usuario sin salida: siempre «Atrás» y «Lo haré
  después».

### 5.7 Página 4: Instalación de la app y permisos

```
+--------------------------------------------------------------------+
|        [portátil]  ~~~~pulso~~~~>  [teléfono: icono FUP aparece]   |
|                                                                    |
|  Instala la app en tu teléfono                                     |
|  FUP envía las notificaciones y las llamadas desde su app. Solo    |
|  hay que instalarla y darle dos permisos.                          |
|                                                                    |
|  +--------------------------------------------------------------+  |
|  | (✓) Enviando la app al teléfono                              |  |
|  |--------------------------------------------------------------|  |
|  | (✓) Instalando                                               |  |
|  |--------------------------------------------------------------|  |
|  | (◌) Abriendo la app                                          |  |
|  |--------------------------------------------------------------|  |
|  | ( ) Acceso a notificaciones                                  |  |
|  | ( ) Permisos de llamadas (opcional)                          |  |
|  | ( ) Emparejando con tu escritorio                            |  |
|  +--------------------------------------------------------------+  |
|                                                                    |
|  [Atrás]                     ● ● ● ● ○           [ Instalar app ]  |
+--------------------------------------------------------------------+
```

- La lista tiene seis filas de 40 (más compactas que `FupStatusRow`, sin círculo de color: icono de 20): estados
  pendiente (círculo vacío `tertiaryLabel`), en curso (anillo indeterminado de 20), hecho (marca `success` que
  se dibuja sola), atención (`alert` `warning`) y error (`x-circle` `danger`). El texto es el nombre real del
  paso (`ob.app.s.*`). Solo una fila está en curso a la vez, excepto «Acceso a notificaciones» y «Permisos de
  llamadas», que esperan una acción del usuario en el teléfono y pueden estar en atención a la vez.
- El primario es «Instalar app» (deshabilitado si no hay `apk`; entonces `wiz.phone.noapk` en un banner
  `warning`). Al pulsarlo se inicia la secuencia y el primario pasa a «Continuar» deshabilitado con el
  anillo de progreso de 20 dentro; se habilita cuando están hechos enviar, instalar, abrir, notificaciones y
  emparejar (llamadas es opcional y no bloquea).
- Detalles por paso:
  - Enviar e instalar: progreso real (si el `adb install` informa de porcentaje, el anillo es determinado).
  - Abrir la app: el icono de FUP aparece en la pantalla del teléfono del escenario con `micro`.
  - Acceso a notificaciones: la fila pasa a atención con texto `ob.app.d.notif` y botón terciario `ob.app.open_notif`
    («Abrir en el teléfono»); se queda esperando (detección real) y, al conceder, marca con destello y háptica
    y el icono de campana del teléfono se enciende.
  - Permisos de llamadas: fila opcional con `ob.app.d.calls` y botones «Conceder» (abre el diálogo existente de
    permisos de llamadas, con su apariencia nueva) y `ob.btn.skip` («Omitir»).
  - Emparejar: automático tras abrir la app; si no concluye en 10 s, fila en error con `ob.app.fail.pair` y
    «Reintentar».
- Errores: fallo de instalación (`wiz.phone.install.fail`, con el código de `adb`) en la fila «Instalando»
  con «Reintentar» y la pista de Xiaomi abierta como `FupBanner`; teléfono desconectado a mitad de camino:
  las filas pendientes pasan a atención con `ob.phone.offline` y el primario se vuelve «Reintentar»;
  desinstalación a mano: se vuelve a la fila de instalación al reintentar.
- «Atrás» disponible hasta que haya un paso en curso; durante la instalación se deshabilita para no dejar
  un `adb install` a medias.

### 5.8 Página 5: Listo

```
+--------------------------------------------------------------------+
|             [portátil con rejilla]  ~pulso~  [teléfono ✓]          |
|                                                                    |
|                           Todo listo                                |
|          Tu teléfono y tu escritorio ya están conectados.          |
|                                                                    |
|  +----------------+  +----------------+  +----------------+        |
|  | [app-window]   |  | [launcher-add] |  | [home]         |        |
|  | Abre una app   |  | Crea un        |  | Abre Inicio    |        |
|  | Haz clic en    |  | lanzador       |  | Ancla Inicio a |        |
|  | una app...     |  | Clic derecho...|  | el Dock y...   |        |
|  +----------------+  +----------------+  +----------------+        |
|                                                                    |
|                       [ Empezar a usar FUP ]                       |
|                           ● ● ● ● ●                                |
+--------------------------------------------------------------------+
```

- Escenario completo; el teléfono recibe la insignia `success` de 40 con la marca que se dibuja sola, el pulso
  viaja una vez y se produce el destello de éxito con háptica. Este es el único momento de «celebración» y es
  breve (sin confeti).
- Título `ob.done.title`, frase `ob.done.body`. Tres `FupCard` pulsables de 208 x 124 en una fila (centradas,
  16 de separación), cada una con icono de 24 en círculo `tint(accent)`, título headline y texto callout:
  «Abre una app» (`app-window`), «Crea un lanzador» (`launcher-add`), «Abre Inicio» (`home`). Son informativas;
  al hacer clic cierran el asistente y ejecutan su acción de ejemplo (enfocar la rejilla; mostrar el menú
  contextual de la primera app; abrir Inicio). En el texto, el nombre del lugar (`ob.done.dock.*`) cambia por
  plataforma («el Dock», «la barra de tareas», «el panel»).
- Primario «Empezar a usar FUP», centrado. Cierra con la ventana desvaneciéndose y mostrando la ventana
  principal.
- Si quedó algo pendiente (teléfono omitido o permiso de llamadas sin dar): un `FupBanner` de `warning` bajo la
  frase con `ob.done.pending` (una línea con lo que falta) y acción «Terminar ahora» que vuelve a esa página.

### 5.9 Hoja de salida

`FupSheet`: título `wiz.cancel.title`, texto `wiz.cancel.body`, botones «Seguir configurando» (primario) y
«Salir» (secundario). Solo se muestra si hay trabajo pendiente (páginas Herramientas, Teléfono y App y
permisos); en Bienvenida y Listo cierra directamente.

### 5.10 Accesibilidad del onboarding

- Todo es operable con teclado y lector de pantalla; el orden de foco coincide con el orden visual.
- Cada cambio de estado en vivo (teléfono detectado, descarga completada, error) se anuncia con
  `QAccessible::updateAccessibility(QAccessibleEvent(widget, QAccessible::NameChanged))` en la fila afectada
  y un `accessibleDescription` actualizado.
- Movimiento reducido: sin desplazamientos, sin pulso viajero, sin respiración; fundidos de 150 ms; los
  cambios de estado se siguen viendo por glifo y texto.
- Texto grande: la ventana mantiene 760 x 560; si el cuerpo del sistema crece más de un 25 %, el contenido
  de la página es desplazable (`FupScrollArea`) y el escenario se reduce.
- Contraste: sobre `background` y sobre tarjetas se cumplen los umbrales de 1.3.

## 6. Nuevas pieles de las pantallas existentes

Cada apartado dice qué cambia respecto al código actual, en el orden en que conviene hacerlo.

### 6.1 Ventana principal (`mainwindow.ui`, `mainwindow.cpp`)

Cambios de estructura:

- Se elimina la barra de menús propia del contenido visual (queda la nativa de macOS en la barra superior del
  sistema; en Windows y Linux se conserva `QMenuBar`, pero sin la `QToolBar` de acciones) y la `QToolBar` actual:
  sus acciones pasan a la barra de herramientas de la cabecera (botones terciarios con icono: recargar
  `refresh`, centro de control, Inicio). El atajo F5 y los demás se conservan.
- `QStatusBar` se elimina: los mensajes pasan a `FupToast` (confirmaciones y errores) y el contador a la
  cabecera («%n aplicación(es)», callout).
- Barra de título unificada en macOS (`useUnifiedTitleBar`), contenido a pantalla completa.
- Tamaños: por defecto 960 x 640 (sustituye a los de 4.2 de `design_desktop_ui.md`), mínimo 720 x 480.

Composición (`MainWindow` pasa a tener tres hijos: `FupSidebar`, la zona de contenido y los toasts):

```
+---------------------+--------------------------------------------------+
| ● ● ●               |                                                  |
|  Dispositivos       |  Pixel 7                      [refresh][home][⌕] |  52 de alto
|  +---------------+  |  ● Conectado · Batería 82 %   42 aplicaciones    |
|  | [tel] Pixel 7 |◄ |--------------------------------------------------|
|  |  Conectado    |  |                                                  |
|  +---------------+  |   [icono] [icono] [icono] [icono] [icono] [icono]  |
|  | [tab] Tableta |  |   Chat    Cámara  Mapas   Música  Notas   Reloj  |
|  |  Sin conexión |  |                                                  |
|  +---------------+  |   ...                                            |
|                     |                                                  |
|  ────────────────   |                                                  |
|  [grid] Centro de   |                                                  |
|        control      |                                                  |
|  [gear] Ajustes     |                                                  |
+---------------------+--------------------------------------------------+
   220 (material Sidebar)            contenido (background)
```

- Barra lateral (`FupSidebar`, 220, material Sidebar): título de sección «Dispositivos» (`sidebar.devices`,
  callout semibold `secondaryLabel`, alineado con los semáforos en 36 de alto); lista de `FupListRow` de 52 de
  alto (variante de dispositivo: icono del dispositivo de 28 en un cuadrado redondeado de 36, nombre headline,
  estado callout: «Conectado», «Sin conexión»; badge de punto + texto si no está emparejado). Sustituye al
  `QComboBox devices` (la clase `devices` se mantiene como modelo de datos oculto o se migra a un modelo
  propio; la señal `currentIndexChanged` pasa a `FupSidebar::deviceSelected`). Pie: dos filas de 32 («Centro de
  control» `sidebar.control` con `grid`, «Ajustes» `sidebar.settings` con `gear`) separadas por línea fina.
- Cabecera de contenido (52 de alto, transparente): nombre del dispositivo (title) a la izquierda con la
  franja de estado debajo en una línea (la lógica de `DeviceStatusWidget::describe` se conserva; se pinta como
  badge con glifo + texto + acción terciaria a la derecha «Desvincular» o «Emparejar»; el widget actual se
  reescribe sobre `FupStatusRow` compacto manteniendo `describe`, `trayLine` y `Action`); a la derecha, botones
  de icono (28 x 28) y `FupSearchField` de 240.
- Rejilla de apps (`FupScrollArea` + vista propia en lugar de `QToolButton` en `WrapLayout`): se mantiene
  `WrapLayout` para el cálculo del flujo, pero cada app es un `AppTile` (widget propio, 96 x 108): icono de 56
  (pixmap de 56 x dpr) sobre un cuadrado redondeado de 64 de fondo transparente, etiqueta callout de una
  línea con elipsis. Estados: reposo sin fondo; hover relleno `fill` radio 14; pulsada escala 0,97 y
  `fillPressed`; foco anillo de 3 px; con lanzador, distintivo de 14 (glifo `link`) en la esquina inferior
  derecha del icono. Se sustituye la hoja de estilos de `mainwindow.ui` (borde de 2 px de `highlight` y relleno
  casi opaco) por el dibujo propio. Foco rodante y teclado: los de 4.4 de `design_desktop_ui.md`.
- Estados vacíos: `FupEmptyState` (4.5) con los textos existentes de `design_desktop_ui.md` 4.5 (`empty.*`) y
  glifos (`usb-cable`, `alert`, `search`, `wrench`).
- Márgenes: contenido 24 a los lados; separación de la rejilla 8; celdas 96 x 108.
- Archivos que cambian: `mainwindow.ui` (se vacía de widgets de contenido; la composición pasa a código en
  `mainwindow.cpp` o a un nuevo `app/ui/main_content.{h,cpp}`), `mainwindow.cpp` (`addLauncherSlot` crea
  `AppTile`, `addDevice` alimenta la barra lateral, la barra de estado y su `showMessage` se enrutan a
  `FupToast`), `device_status_widget.{h,cpp}` (repintado sobre el kit, misma API), `AppAdder` (sin cambios de
  lógica).

### 6.2 Inicio / Launchpad (nuevo código de `HomeWindow`, sección 7 de `design_desktop_ui.md`)

- Los tres estilos usan el armazón sin marco descrito allí, con material y animación nuevos:
  - Cuadrícula grande: HUD, radio 22, borde fino blanco al 12 % y sombra del sistema; búsqueda como
    `FupSearchField` de 320; iconos de 96 (cuadrado redondeado de 22 % de radio) con etiqueta body en
    peso Medium (sobre material); cabecera con botón de estilo (`FupSegmented` de tres iconos `grid`,
    `menu-compact`, `list`, en lugar del menú desplegable) y cerrar.
  - Menú compacto: Popover, radio 14; «Fijadas» y «Todas las apps» con `FupSectionHeader`; teselas de 96 x 84
    con hover y pulsación como `AppTile`; letras sticky con fondo del material.
  - Lista: Menu, radio 14, filas de `FupListRow` de 32 con icono de 24.
- Apertura y cierre: resorte `sheet` con origen en el punto de anclaje (3.6). El cambio de estilo no
  recrea la ventana de golpe: el contenido saliente se funde y el entrante entra con el desplazamiento
  de 3.5 mientras la ventana cambia de tamaño con un `SpringRect`.
- `AppDelegate`: pinta hover y pulsación con una animación por índice (`QHash<QModelIndex, SpringAnimation*>`
  acotada a los índices visibles y los últimos 8 tocados; los resortes en reposo se destruyen).
- Borde de desplazamiento (2.4) bajo la búsqueda.
- Sin material: `secondaryBackground`, sombra e3, misma geometría.

### 6.3 Centro de control (sección 8 de `design_desktop_ui.md`)

- Ventana de 900 x 620 (mín. 720 x 480) con barra de título unificada, fondo `groupedBackground` y título
  grande «Centro de control» en la cabecera (largeTitle).
- Rejilla de tarjetas de dispositivo (como el Centro de control de Parallels): `FupCard` pulsable de 264 x 168:
  icono del dispositivo de 56 en un cuadrado redondeado de 72 con degradado suave (de `label` al 8 % a `label`
  al 14 %, vertical), nombre headline, `FupBadge` de conexión («USB», «Wi-Fi», «Sin conexión») y otro de
  emparejado, última conexión en caption. La tarjeta seleccionada lleva anillo de acento de 3 px y marca.
- Inspector: panel de 320 que entra por la derecha con `default` (la rejilla se reordena con `SpringRect`
  por tarjeta). Contenido: icono grande de 96 con una insignia de lápiz de 28 en la esquina (clic en el icono o
  en la insignia abre el selector); nombre en `FupTextField` (title) sin borde hasta recibir foco; grupos de
  `FupCard` de formulario con filas de 44 («Conexión», «Emparejamiento», «App FUP», «Última conexión»,
  «Identificador») y listas de acciones como `FupListRow` con icono (reconectar `refresh`, emparejar `link`,
  abrir Inicio `home`, lanzador de Inicio `launcher-add`, anclar `dock`, lanzadores de apps `app-window`), y al
  final, separada, «Olvidar dispositivo...» en `danger` con confirmación mediante `FupSheet` (botón
  destructivo de confirmación). El grupo «Presentación de Inicio» usa `FupSegmented` (estilo), un `QSlider`
  restilizado (pista de 4 de alto `fill`, relleno `accent`, pulgar de 20 blanco con sombra e1) y
  `FupToggle` para las casillas.
- Selector de icono: un popover (material Popover, radio 14, sombra e2, flecha de 10) anclado al icono con
  tres teselas de 72 x 72 (radio 16, mismo degradado, glifo de 36 en `label`), la seleccionada con anillo de
  3 px y marca; debajo, botón secundario «Elegir imagen...» y terciario «Restablecer»; también se acepta
  arrastrar una imagen sobre el icono grande (se resalta el contenedor con anillo de acento mientras se arrastra;
  las reglas de recorte y límites de 8.3 de `design_desktop_ui.md` siguen). El cambio se refleja al instante en la
  tarjeta y en la barra lateral.
- Estado vacío: `FupEmptyState` con `phone`.

### 6.4 Ajustes (`configdialog.{h,cpp,ui}`)

- Pasa de `QDialog` con `QTabWidget` y formulario añadido por código a una ventana propia
  `SettingsWindow` (macOS: `useUnifiedTitleBar`; 640 x 520, ancho fijo, alto según la pestaña con animación
  `default`) con una barra de pestañas de iconos (`FupTabBar`: icono de 24 sobre texto caption, cada pestaña de
  72 x 56, la activa con relleno `tint(accent)` radio 10) y contenido en `groupedBackground`.
- Pestañas e iconos: Herramientas (`wrench`), Ventanas (`app-window`), Notificaciones (`bell`), Avanzado
  (`sliders`). Contenido de `design_desktop_ui.md` 5 sin cambios, presentado como grupos de macOS Ajustes
  del sistema (4.3): título de sección, tarjeta de filas de 44 con etiqueta a la izquierda y control a la
  derecha, pie explicativo en caption. Sustituye `QCheckBox` por `FupToggle` donde es un ajuste de estado
  (modo coherencia, escuchar llamadas, comprobar actualizaciones) y deja casillas solo en listas de selección;
  los `QComboBox` pasan a botones desplegables con chevron (menú nativo al pulsar).
- Decisión que cambia respecto a `design_desktop_ui.md` 5.1: los cambios se aplican en el acto (convención de
  macOS y Windows 11), sin Aceptar ni Cancelar; la ventana solo se cierra. Cada control guarda en
  `Config` al cambiar (los campos de texto al terminar de editar), y las rutas se validan al instante (icono de
  marca o aviso al final de la fila). «Forzar una resolución grande» sigue pidiendo confirmación, ahora con
  `FupSheet` (botón por defecto «Cancelar»; el destructivo «Activar»). `ConfigDialog::accept()` y `save()`
  se sustituyen por guardado por control.
- Pestaña Herramientas: las tres filas del onboarding (`FupStatusRow` compactas de 48 con la misma máquina de
  estados), «Verificar ahora» como terciario y `FupToggle` de actualizaciones automáticas.
- Se retiran del `.ui` los marcadores de texto («Dialog», «Main», «Devices») y todo texto pasa a `tr()`
  con id (ya definido en `design_desktop_ui.md`).

### 6.5 Popups de notificación (`notification_popup.cpp`, `popup_style.cpp`)

- Constantes de `popup_style`: `kCardRadius` 10 a 14; `kCardPadding` 12 se mantiene; `kIconSize` 40 con
  radio del 22 %; `kButtonHeight` 28 a 26 (botones de acción secundarios radio 8, caption headline).
  `cardFill` y `cardBorder` pasan a los tokens (`secondaryBackground` y `separator`) y la tarjeta usa
  material Popover en macOS (ventana sin marco con `applyMaterial`) y sombra e2 dibujada en las demás.
- Anatomía: icono de la app a la izquierda; título headline (una línea), cuerpo callout (hasta 3 líneas,
  elipsis, texto plano), hora en caption `secondaryLabel` arriba a la derecha; botón de cerrar (`x`, 20) que
  solo aparece en hover o foco (fundido de 100 ms); botones de acción en una fila bajo el texto; respuesta en
  línea con `FupTextField` y botón de enviar `FupButton` primario de 26 (deshabilitado con texto vacío, como hoy).
- Movimiento: la entrada y salida (`sheet`, 24 px desde el borde de la esquina elegida) y el reflujo de la pila
  cuando una tarjeta sale (las demás se desplazan con `SpringRect`/`SpringAnimation`) sustituyen a las
  animaciones de geometría actuales (que además siguen protegidas con `QPointer`); la barra de cierre
  automático se retira (el temporizador de 6/10/15 s se conserva sin indicador visible; el puntero encima lo
  pausa, como hoy si ya lo hace).
- Movimiento reducido: sin desplazamiento, fundido de 150 ms (el ajuste «Reducir movimiento» ya existe y se
  respeta, ahora vía `FupTheme::reducedMotion()`).

### 6.6 Popup de llamada (`call_popup.cpp`)

- Tarjeta de 380 de ancho, radio 16, material Popover. Avatar redondo de 56 (la inicial o `phone`, con el
  degradado de las tarjetas de dispositivo); nombre o número en title semibold; estado en callout
  (`secondaryLabel`): «Llamada entrante...», «En llamada · 00:32» (cifras en celdas fijas), «Llamada
  perdida».
- Entrante: el avatar late con un anillo que se expande de 1 a 1,25 y se desvanece (0,35 a 0) cada 1,5 s;
  movimiento reducido: sin latido, solo el avatar y el texto. Botones: «Contestar» (píldora de 44, `success`, texto blanco, icono
  `call-answer`) y «Rechazar» (píldora de 44, `danger`, `call-end`), 150 de ancho como hoy
  (`kCallButtonWidth`), 12 de separación; pulsación 0,97 con respuesta inmediata. En llamada: «Colgar»
  (`danger`) y el interruptor «Escuchar» (experimental) como `FupToggle` con su texto; botones terciarios
  «Arreglar...» y «¿Por qué?».
- Transiciones entre estados (entrante a en llamada a terminada): la tarjeta mantiene su sitio y su ancho;
  el texto y los botones se funden en 150 ms y la altura se anima con `default`; sin saltos.
- Los colores de llamada siguen siendo los únicos tokens fijos (`success`, `danger`).

### 6.7 Diálogo de salir (`MainWindow::confirmQuit`)

- Sustituir `QMessageBox` por `FupSheet`: título `quit.title` («¿Salir de FUP?»), texto `quit.body`, botones
  «Cancelar» (secundario, Esc) y «Salir» (primario, Intro). Si hay ventana principal visible, la hoja cae de
  su borde superior; si se invoca desde la bandeja y no hay ventana, se muestra como panel centrado con la
  misma apariencia. No se pide confirmación si no hay ventanas de teléfono abiertas ni llamada en curso (misma
  condición que hoy).

### 6.8 Otros diálogos propios

`CallPermissionDialog` pasa a una hoja/ventana con la misma apariencia (lista de cuatro permisos como filas
de 40 con estado, primario «Conceder»); mensajes de error de scrcpy (`scrcpyFailedSlot`), de lanzadores y de
herramientas: `FupSheet` (críticos) o `FupToast` (informativos). `QMessageBox` desaparece del código propio.
Menús contextuales y de bandeja se mantienen nativos (decisión: los menús nativos ya son Apple-level en macOS
y accesibles en todos los sistemas), pero con los iconos de plantilla del kit a 16 donde aplique.

## 7. Plan de implementación en cuatro fases

Estructura nueva: `app/ui/` (y `app/ui/onboarding/`, `app/ui/icons/`). `FUP.pro` (propiedad de quien lleve la
fase 1, y después cada fase añade sus líneas en un bloque propio): `INCLUDEPATH += ui`, `HEADERS`/`SOURCES`
de `ui/*`, `RESOURCES += ui/icons.qrc`, `macx { OBJECTIVE_SOURCES += ui/mac_effects.mm; LIBS += -framework
AppKit -framework Cocoa }`. Reglas: nombres en `snake_case`, un par de archivos por componente, comentarios en
inglés, sin tests nuevos, compilar en directorio sombra.

### Fase 1: kit (bloquea a las demás)

Una sola persona. Termina cuando existe la galería de desarrollo (un widget `ui/kit_gallery.{h,cpp}`
accesible con la variable `FUP_UI_GALLERY=1`, que muestra todos los componentes y estados en claro y oscuro;
no es un test) y la compilación es limpia.

| Archivo | Contenido |
|---|---|
| `ui/fup_theme.{h,cpp}` | tokens, `font(Role)`, `color(Token)`, `isDark`, `reducedMotion`, `reduceTransparency`, `onColor`, señal `themeChanged` |
| `ui/fup_clock.{h,cpp}` | reloj compartido a la tasa de refresco |
| `ui/spring_animation.{h,cpp}` | `Spring`, `SpringAnimation`, `SpringPoint`, `SpringRect`, `SpringColor` |
| `ui/fup_shadow.{h,cpp}` | sombras nueve-parches con caché |
| `ui/fup_icon.{h,cpp}`, `ui/icons.qrc`, `ui/icons/*.svg` | pixmaps teñidos y caché; los SVG los dibuja image-designer; `padToSquare` |
| `ui/fup_label.{h,cpp}` | texto con interlineado y elipsis |
| `ui/fup_button.{h,cpp}` | los cinco botones |
| `ui/fup_card.{h,cpp}` | tarjeta, tarjeta pulsable y grupo de formulario |
| `ui/fup_toggle.{h,cpp}` | interruptor |
| `ui/fup_segmented.{h,cpp}` | control segmentado |
| `ui/fup_search_field.{h,cpp}`, `ui/fup_text_field.{h,cpp}` | campos |
| `ui/fup_list_row.{h,cpp}` | fila de barra lateral y de lista |
| `ui/fup_section_header.{h,cpp}`, `ui/fup_badge.{h,cpp}` | cabecera de sección y badge |
| `ui/fup_progress_bar.{h,cpp}`, `ui/fup_progress_ring.{h,cpp}` | progreso |
| `ui/fup_status_row.{h,cpp}`, `ui/fup_banner.{h,cpp}`, `ui/fup_empty_state.{h,cpp}` | filas y estados |
| `ui/fup_toast.{h,cpp}`, `ui/fup_sheet.{h,cpp}`, `ui/fup_tooltip.{h,cpp}` | superficies flotantes |
| `ui/fup_stack.{h,cpp}`, `ui/fup_scroll_area.{h,cpp}`, `ui/fup_disclosure.{h,cpp}`, `ui/fup_tab_bar.{h,cpp}`, `ui/fup_sidebar.{h,cpp}` | contenedores y navegación |
| `ui/mac_effects.{h,mm}` | sección 2.2 (con versión vacía para otros sistemas dentro de `mac_effects.h` mediante `#ifdef Q_OS_MACOS`) |
| `ui/kit_gallery.{h,cpp}` | galería de desarrollo |

Cambios en archivos existentes de la fase: `popup_style_mac.cpp` (retirar la lectura de preferencias a favor de
`mac_effects::reduceMotion`, sin cambiar la API de `popup_style`), `main.cpp` (instalar `FupTooltip` y llamar a
`FupTheme::init`), `FUP.pro`.

### Fase 2: onboarding (en paralelo con la fase 3 y la 4, tras el kit)

Propietario: valeria A (la misma que lleva `tools_manager`).

| Archivo | Contenido |
|---|---|
| `ui/onboarding/onboarding_window.{h,cpp}` | ventana, barra inferior, indicador, `FupStack`, hoja de salida, teclado |
| `ui/onboarding/onboarding_stage.{h,cpp}` | escenario (5.2) |
| `ui/onboarding/page_welcome.{h,cpp}` | 5.4 |
| `ui/onboarding/page_tools.{h,cpp}` | 5.5, usa `ToolsStatusWidget` o su modelo (`tools_manager`) como fuente de estado; la parte visual se reescribe con `FupStatusRow` |
| `ui/onboarding/page_phone.{h,cpp}` | 5.6 |
| `ui/onboarding/page_app.{h,cpp}` | 5.7 |
| `ui/onboarding/page_done.{h,cpp}` | 5.8 |

Sustituye a `onboarding_dialog.{h,cpp}` (que se elimina o queda sin uso). Cierra la fase: apertura en el primer
arranque y desde Ayuda, en claro y oscuro, con movimiento reducido y solo con teclado.

### Fase 3: ventana principal y Ajustes

Propietario: valeria B (la de `mainwindow.*`).

| Archivo | Contenido |
|---|---|
| `ui/main_content.{h,cpp}` | cabecera, búsqueda, rejilla y estados vacíos |
| `ui/app_tile.{h,cpp}` | `AppTile` (compartido con la fase 4 para el Menú compacto) |
| `ui/settings_window.{h,cpp}` | Ajustes en formato de grupos, ligados a `Config` |
| cambios en `mainwindow.{h,cpp,ui}`, `device_status_widget.{h,cpp}`, `configdialog.*` (se retira) | 6.1 y 6.4 |

### Fase 4: Inicio, Centro de control y popups

Tres frentes en paralelo con propiedad disjunta:

| Frente | Archivos |
|---|---|
| Inicio (valeria C) | `ui/home/home_window.{h,cpp}`, `ui/home/home_model.{h,cpp}`, `ui/home/home_proxy.{h,cpp}`, `ui/home/app_delegate.{h,cpp}`, `ui/home/style_grid.{h,cpp}`, `ui/home/style_menu.{h,cpp}`, `ui/home/style_list.{h,cpp}` |
| Centro de control (valeria D) | `ui/control_center/control_center_window.{h,cpp}`, `device_card.{h,cpp}`, `device_inspector.{h,cpp}`, `icon_picker.{h,cpp}` |
| Popups y diálogos (valeria E) | cambios en `popup_style.{h,cpp}`, `notification_popup.cpp`, `call_popup.cpp`, `call_permission_dialog.cpp` y `confirmQuit` en `mainwindow.cpp` |

Orden dentro de la fase 4: primero popups (rápido y visible), después Inicio y Centro de control.

Reglas de coordinación: el kit solo se modifica por quien lo posee (fase 1); cualquier necesidad nueva se pide
en el informe y se añade ahí. Los textos nuevos de cada fase se escriben en `.swarm/i18n_<tarea>.md` con
español e inglés y diego los vuelca a los `.ts`. La verificación (elena) usa el emulador abierto y
capturas en claro, oscuro, transparencia reducida y movimiento reducido.

## 8. Textos nuevos (`tr("English", "id")`)

Se reutilizan los ids ya definidos en `design_desktop_ui.md` (`tool.*`, `wiz.cancel.*`, `wiz.phone.*` que se
indican, `empty.*`, `settings.*`, `home.*`, `cc.*`, `main.*`, `menu.*`, `msg.*`). Las cadenas nuevas:

| id | Español | English (texto fuente) |
|---|---|---|
| ob.window.title | FUP | FUP |
| ob.step.name | Paso %1 de %2: %3 | Step %1 of %2: %3 |
| ob.step.welcome | Bienvenida | Welcome |
| ob.step.tools | Herramientas | Tools |
| ob.step.phone | Teléfono | Phone |
| ob.step.app | App y permisos | App and permissions |
| ob.step.done | Listo | Done |
| ob.stage.desc | Ilustración: un teléfono y un portátil conectados | Illustration: a phone and a laptop connected |
| ob.btn.start | Empezar | Start |
| ob.btn.later | Ahora no | Not now |
| ob.btn.back | Atrás | Back |
| ob.btn.continue | Continuar | Continue |
| ob.btn.skip | Omitir | Skip |
| ob.btn.retry | Reintentar | Retry |
| ob.btn.install_app | Instalar app | Install app |
| ob.btn.finish | Empezar a usar FUP | Start using FUP |
| ob.btn.later_phone | Lo haré después | I'll do it later |
| ob.btn.finish_now | Terminar ahora | Finish now |
| ob.welcome.title | Bienvenido a FUP | Welcome to FUP |
| ob.welcome.body | Tu teléfono Android, integrado con tu escritorio: notificaciones, llamadas y apps en sus propias ventanas. | Your Android phone, built into your desktop: notifications, calls and apps in their own windows. |
| ob.welcome.hint | Tarda unos minutos. Puedes parar cuando quieras. | It takes a few minutes. You can stop whenever you like. |
| ob.tools.title | Instalemos lo necesario | Let's install what you need |
| ob.tools.body | FUP usa herramientas de apoyo para hablar con tu teléfono. Las descargamos por ti y comprobamos cada archivo antes de instalarlo. | FUP uses supporting tools to talk to your phone. We download them for you and check every file before installing it. |
| ob.tools.row.adb.desc | Habla con el teléfono por USB | Talks to the phone over USB |
| ob.tools.row.scrcpy.desc | Muestra las apps en tu pantalla | Shows the apps on your screen |
| ob.tools.row.server.desc | La parte que corre en el teléfono | The part that runs on the phone |
| ob.tools.slow | Tarda más de lo normal | Taking longer than usual |
| ob.tools.cancel_one | Cancelar la descarga de %1 | Cancel the download of %1 |
| ob.tools.own | Usar mis propias herramientas | Use my own tools |
| ob.tools.hash_twice | Esto se ha repetido. Descarga la última versión de FUP e inténtalo de nuevo. | This keeps happening. Download the latest version of FUP and try again. |
| ob.tools.badge.system | En el sistema | On this system |
| ob.tools.badge.installed | Instalado | Installed |
| ob.tools.pct | %1 % | %1% |
| ob.phone.title | Conecta tu teléfono | Connect your phone |
| ob.phone.body | Activa la depuración por USB y conecta el cable. FUP detecta el teléfono solo. | Turn on USB debugging and connect the cable. FUP detects the phone on its own. |
| ob.phone.s1 | Abre Ajustes > Acerca del teléfono y toca siete veces «Número de compilación». | Open Settings > About phone and tap «Build number» seven times. |
| ob.phone.s2 | Entra en Ajustes > Sistema > Opciones de desarrollador y activa «Depuración por USB». | Go to Settings > System > Developer options and turn on «USB debugging». |
| ob.phone.s3 | Conecta el cable y toca «Permitir» en el aviso del teléfono. | Connect the cable and tap «Allow» on the phone's prompt. |
| ob.phone.screen.l1 | Ajustes | Settings |
| ob.phone.screen.l2 | Opciones de desarrollador | Developer options |
| ob.phone.screen.l3 | Depuración USB | USB debugging |
| ob.phone.searching | Buscando tu teléfono... | Looking for your phone... |
| ob.phone.waiting_auth | Mira la pantalla del teléfono y toca «Permitir» en «¿Permitir la depuración por USB?». | Look at the phone screen and tap «Allow» on «Allow USB debugging?». |
| ob.phone.found | %1 detectado | %1 detected |
| ob.phone.found.sub | Listo para instalar la app de FUP. | Ready to install the FUP app. |
| ob.phone.offline | El teléfono no responde. Reconecta el cable. | The phone is not responding. Reconnect the cable. |
| ob.phone.multi | Hay varios teléfonos conectados. Elige uno. | Several phones are connected. Choose one. |
| ob.phone.help.title | ¿No aparece? | Not showing up? |
| ob.phone.help.body | Prueba con otro cable (algunos solo cargan), desbloquea la pantalla y comprueba que el modo USB sea «Transferencia de archivos». | Try another cable (some only charge), unlock the screen and check that the USB mode is «File transfer». |
| ob.app.title | Instala la app en tu teléfono | Install the app on your phone |
| ob.app.body | FUP envía las notificaciones y las llamadas desde su app. Solo hay que instalarla y darle dos permisos. | FUP sends notifications and calls from its app. It only needs to be installed and given two permissions. |
| ob.app.s.send | Enviando la app al teléfono | Sending the app to the phone |
| ob.app.s.install | Instalando | Installing |
| ob.app.s.open | Abriendo la app | Opening the app |
| ob.app.s.notif | Acceso a notificaciones | Notification access |
| ob.app.s.calls | Permisos de llamadas (opcional) | Call permissions (optional) |
| ob.app.s.pair | Emparejando con tu escritorio | Pairing with your desktop |
| ob.app.d.notif | En el teléfono, activa FUP en «Acceso a notificaciones». | On the phone, turn on FUP under «Notification access». |
| ob.app.d.calls | Te permiten responder y colgar llamadas desde aquí. | They let you answer and hang up calls from here. |
| ob.app.open_notif | Abrir en el teléfono | Open on the phone |
| ob.app.grant | Conceder | Grant |
| ob.app.fail.pair | No se pudo emparejar. Desbloquea el teléfono y reintenta. | Could not pair. Unlock the phone and try again. |
| ob.done.title | Todo listo | All set |
| ob.done.body | Tu teléfono y tu escritorio ya están conectados. | Your phone and your desktop are now connected. |
| ob.done.tip1.title | Abre una app | Open an app |
| ob.done.tip1.body | Haz clic en una app para abrirla en su propia ventana. | Click an app to open it in its own window. |
| ob.done.tip2.title | Crea un lanzador | Create a launcher |
| ob.done.tip2.body | Haz clic derecho en una app y elige «Agregar lanzador» para tenerla en %1. | Right-click an app and choose «Add launcher» to keep it in %1. |
| ob.done.tip3.title | Abre Inicio | Open Home |
| ob.done.tip3.body | Ancla Inicio a %1 y verás las apps de tu teléfono al instante. | Pin Home to %1 and you will see your phone's apps instantly. |
| ob.done.dock.mac | el Dock | the Dock |
| ob.done.dock.win | la barra de tareas | the taskbar |
| ob.done.dock.linux | el panel | the panel |
| ob.done.pending | Falta: %1. Puedes completarlo desde Ayuda > Configurar teléfono... | Missing: %1. You can finish it from Help > Set up phone... |
| quit.title | ¿Salir de FUP? | Quit FUP? |
| quit.body | Se cerrarán las ventanas del teléfono y dejarás de recibir sus notificaciones y llamadas. | Phone windows will close and you will stop receiving its notifications and calls. |
| quit.confirm | Salir | Quit |
| ui.cancel | Cancelar | Cancel |
| ui.ok | Aceptar | OK |
| ui.activate | Activar | Turn on |
| sidebar.devices | Dispositivos | Devices |
| sidebar.control | Centro de control | Control center |
| sidebar.settings | Ajustes | Settings |
| sidebar.add_device | Agregar un teléfono | Add a phone |
| header.refresh | Actualizar | Refresh |
| header.home | Inicio | Home |
| header.search | Buscar | Search |
| ui.close | Cerrar | Close |
| ui.show_details | Mostrar detalles | Show details |
| ui.hide_details | Ocultar detalles | Hide details |
| ui.tab.tools | Herramientas | Tools |
| ui.status.ok | Todo en orden | All good |
| a11y.progress | %1 por ciento | %1 percent |
| a11y.step.done | completado | completed |
| a11y.step.current | paso actual | current step |

Los ids existentes que el onboarding nuevo reutiliza tal cual: `wiz.cancel.title`, `wiz.cancel.body`,
`wiz.cancel.leave`, `wiz.cancel.stay`, `wiz.phone.xiaomi.title`, `wiz.phone.xiaomi.body`,
`wiz.phone.dev.noperm`, `wiz.phone.install.fail`, `wiz.phone.noapk`, `tool.name.*` (`tool.adb.name`,
`tool.scrcpy.name`, `tool.server.name`), `tool.state.*`, `tool.btn.*`, `tool.err.*`, `tool.offline.*`,
`tool.summary`. Los ids `wiz.welcome.*`, `wiz.tools.*`, `wiz.phone.s*`, `wiz.done.*` y `wiz.step.n` quedan
sustituidos por los `ob.*` (diego los retira de los `.ts` en la fase 2).

## 9. Notas de riesgo y puntos sin verificar

- `NSVisualEffectView` como hermano bajo la vista de Qt 5.15 con ventana translúcida: sin verificar en este
  repositorio; es la parte con más riesgo. La alternativa sólida está definida y debe funcionar siempre.
- La háptica y `SCRCPY_ICON_PATH` (ver `design_desktop_ui.md` 8.6) no están verificadas.
- Cifras tabulares: Qt 5.15 no las ofrece; se resuelve con celdas fijas, solo en tiempos y porcentajes.
- Rendimiento: `FupClock` y las sombras con caché están pensados para 60 y 120 Hz; medir en una pantalla de 120
  Hz con 80 apps en la rejilla (los resortes por índice del `AppDelegate` se acotan por eso).
- Colores del acento: el cálculo de `onColor` y de `accentText` hay que probarlo con los siete acentos de macOS
  y con un acento personalizado de Windows.
- Windows 11: el material «Mica» no se usa (requiere API nativa); la alternativa sólida es la decisión
  definitiva en esa plataforma.

## 10. Ajustes: uno global y uno por dispositivo (modelo Parallels)

Decisión: dos lugares y nada más. Los valores globales son los predeterminados de todos los dispositivos; el
panel de cada dispositivo guarda solo lo que se aparta de ellos (una clave por dispositivo; si no existe, rige
el valor global). Esto sustituye la estructura de 5 de `design_desktop_ui.md` y de 6.4 de este documento (las
pestañas Ventanas y Notificaciones globales se reparten como se indica aquí).

Convención de claves: global = clave actual de `Config` en `[General]` o `[device]` según hoy; por
dispositivo = `devices/<id>/<clave>` (el grupo que ya usa `DevConfig`). «Existe» = ya está en `config.cpp`;
«Nueva» = se añade.

### 10.1 Ajustes globales (Cmd+, / Ctrl+,)

Ventana `SettingsWindow` de 6.4 (640 de ancho, barra de pestañas de iconos, grupos al estilo de Ajustes del
Sistema, cambios en el acto). Cuatro pestañas:

| Pestaña | Control | Clave | Estado |
|---|---|---|---|
| General | Idioma: Automático, Español, English (`FupSegmented` de tres; se aplica al reiniciar y lo dice) | `ui/language` (`auto`, `es`, `en`) | Nueva (hoy sigue al sistema) |
| General | Abrir FUP al iniciar sesión (`FupToggle`) | sin clave: el estado lo da `QAutostart` (entrada del sistema) | Existe (biblioteca `QAutostart`) |
| General | Buscar actualizaciones de las herramientas (`FupToggle`) | `checkUpdates` (booleano, por defecto sí) | Nueva |
| General | Reducir movimiento: Automático, Sí, No | `ui/reducedMotion` | Existe |
| Herramientas | Tres filas `FupStatusRow` (adb, scrcpy, servidor) con versión, origen (FUP o sistema) y acciones «Descargar», «Usar la del sistema» / «Usar la de FUP», «Reinstalar» | `adbPath`, `scrcpyPath`, `scrpcyServerPath` (prefijo `!` = ruta personalizada desactivada) | Existen |
| Herramientas | «Verificar ahora» y, si hay, «Actualizar» (resumen y versión nueva) | | |
| Notificaciones | Estilo: ventana con botones o notificación del sistema | `ui/notificationStyle` | Existe |
| Notificaciones | Posición de las ventanas emergentes | `ui/popupCorner` | Existe |
| Notificaciones | Pausar ventanas emergentes | `ui/popupsPaused` | Existe |
| Notificaciones | Escuchar llamadas (experimental), valor por defecto | `calls/listenExperimental` | Existe |
| Avanzado | Valores por defecto de los dispositivos: una ventana por aplicación | `coherence` | Existe |
| Avanzado | Valores por defecto: modo de vídeo (escalar, centrar, forzar) | `renderMode` | Existe |
| Avanzado | Valores por defecto: códec (H.264, H.265, AV1) | `videoCodec` | Existe |
| Avanzado | Valores por defecto: tamaño de pantalla virtual (casilla y ancho x alto) | `customScreenSize` | Existe |
| Avanzado | Exigir emparejamiento (`FupToggle`; apagado = modo `warn`) | `authMode` (`warn`, `enforce`) | Existe, sin control hoy |
| Avanzado | Rutas propias (adb, scrcpy, servidor) | las mismas claves que Herramientas | Existen |
| Avanzado | Dirección de la lista de herramientas, con aviso de seguridad | `toolsManifestUrl` | Nueva |
| Avanzado | Borrar caché (acción de Archivo > Borrar caché) | | Existe |

`flexDisplay` (clave existente en `Config`) no tiene control hoy; no se expone hasta que valeria confirme qué
hace y para quién tiene sentido. Las rutas se muestran solo en Avanzado; Herramientas es el estado y las
acciones, Avanzado es la configuración fina (misma regla que macOS: lo habitual a la vista, lo raro detrás).

### 10.2 Panel de cada dispositivo

Estructura: en el Centro de control, al elegir la tarjeta de un dispositivo se entra en su página de ajustes
(sustituye al inspector lateral de 6.3: más espacio y la misma navegación que Ajustes del Sistema). Transición
de empuje horizontal con `default` (3.5); botón «‹ Dispositivos» arriba a la izquierda y Esc vuelven.

```
+--------------------------------------------------------------------------+
| ● ● ●   ‹ Dispositivos                                                    |
|------------------+-------------------------------------------------------|
|  [icono 56]      |  Pantalla                                             |
|  Pixel 7         |                                                       |
|  ● USB · Empar.  |  Ventanas                                             |
|                  |  +-------------------------------------------------+  |
|  General         |  | Una ventana por aplicación               [ ●  ] |  |
|  Pantalla      ◄ |  |-------------------------------------------------|  |
|  Audio           |  | Tamaño de pantalla virtual  [1080] x [2340]  dpi|  |
|  Notificaciones  |  |-------------------------------------------------|  |
|  y llamadas      |  | Vídeo en ventanas                  [Escalar  v] |  |
|  Inicio          |  | Códec                              [H.264    v] |  |
|  Avanzado        |  +-------------------------------------------------+  |
|                  |  Tamaño por aplicación                                |
|                  |  +-------------------------------------------------+  |
|                  |  | [ico] Chrome                     1280 x 800   ✕ |  |
|                  |  | [ico] Notas                      1024 x 768   ✕ |  |
|                  |  | [+ Agregar aplicación...]                       |  |
|                  |  +-------------------------------------------------+  |
+------------------+-------------------------------------------------------+
   190 de ancho (sidebarFallback / material Sidebar)         contenido
```

Barra lateral de secciones: cabecera con icono de 56 y nombre y estado del dispositivo (callout), después seis
`FupListRow` de 32 con icono de 20 (General `phone`, Pantalla `monitor`, Audio `volume`, Notificaciones y llamadas `bell`,
Inicio `grid`, Avanzado `sliders`; los iconos nuevos están en 10.4).
Contenido: `FupScrollArea` con grupos de tarjetas (4.3), 24 de margen. Todo se guarda en el acto.

| Sección | Control | Clave por dispositivo | Cae a (global) | Estado |
|---|---|---|---|---|
| General | Nombre (campo, 40 caracteres) | `devices/<id>/name` | modelo del dispositivo | Nueva (registro de dispositivos, 9.2 de `design_desktop_ui.md`) |
| General | Icono (preajuste o imagen) | `devices/<id>/iconKind` (`phone`, `tablet`, `foldable`, `custom`), `devices/<id>/iconPath` | `phone` | Nueva |
| General | Conexión, emparejamiento, app FUP, última conexión, identificador (solo lectura) | `devices/<id>/lastSeen` | | Nueva (`lastSeen`) |
| General | Reconectar, Emparejar / Desemparejar | acciones, sin clave | | |
| Pantalla | Una ventana por aplicación | `devices/<id>/coherenceMode` (entero; 0 = global) | `coherence` | Existe |
| Pantalla | Tamaño de pantalla virtual (casilla + ancho x alto; la casilla es el prefijo `!`) | `devices/<id>/screenSize` | `customScreenSize` | Existe |
| Pantalla | DPI de la pantalla virtual (campo numérico, vacío = automático) | `devices/<id>/displayDpi` | automático | Nueva |
| Pantalla | Vídeo en ventanas | `devices/<id>/renderMode` | `renderMode` | Nueva (global existe) |
| Pantalla | Códec | `devices/<id>/videoCodec` | `videoCodec` | Nueva (global existe) |
| Pantalla | Tamaño por aplicación (lista; añadir, editar, quitar) | `devices/<id>/apps/<pkg>/screenSize` | `devices/<id>/screenSize` | Existe (`Config::screenSize4Pkg`) |
| Audio | Reenviar el audio del teléfono (`FupToggle`) | `devices/<id>/audio` (por defecto sí) | sí | Nueva |
| Audio | Escuchar llamadas (experimental) | `devices/<id>/callListen` | `calls/listenExperimental` | Nueva (global existe) |
| Notificaciones y llamadas | Mostrar las notificaciones de este teléfono | `devices/<id>/notificationsEnabled` | sí | Nueva (hoy es la acción `actionNotifications` y `notifStatus`) |
| Notificaciones y llamadas | Mostrar las llamadas | `devices/<id>/callsEnabled` | sí | Nueva |
| Notificaciones y llamadas | Permisos de llamadas... | abre `CallPermissionDialog` | | Existe |
| Inicio | Estilo, tamaño de iconos, nombres, orden, cerrar al abrir, recordar posición, fijadas | las claves `launchpad*` de 7.6 de `design_desktop_ui.md` | según sistema | Nuevas (ya definidas) |
| Inicio | Agregar o quitar el lanzador de Inicio, anclar | acciones | | |
| Avanzado | Reconectar automáticamente al conectar el cable | `devices/<id>/autoReconnect` (por defecto sí) | sí | Nueva |
| Avanzado | Emparejar de nuevo, desemparejar | acciones | | |
| Avanzado | Olvidar dispositivo... (zona destructiva, al final) | acción (8.4) | | |

Lista «Tamaño por aplicación»: filas de 44 con icono de la app (28), nombre, tamaño `1280 x 800` en
`secondaryLabel` y botón `x` para quitar la excepción; «Agregar aplicación...» abre un selector (lista con
búsqueda de las apps del dispositivo) y después una hoja con ancho x alto. Una fila editada se funde y se
reordena con `default`. Valor vacío = hereda.

Texto de herencia: bajo un control que difiere del global aparece un enlace terciario `set.reset_default`
(«Usar el valor general») que borra la clave del dispositivo; los controles que hoy usan el valor global
muestran el valor con `secondaryLabel` y la etiqueta «General» (`FupBadge`).

### 10.3 Dónde abre cada acción

| Acción | Resultado |
|---|---|
| Cmd+, / Ctrl+, / «Ajustes» de la barra lateral y del menú | `SettingsWindow`, pestaña General |
| «Verificar herramientas...» | `SettingsWindow`, pestaña Herramientas, con una comprobación en curso |
| `actionDevice_settings` («Ajustes del dispositivo», en la barra de herramientas y en el menú Dispositivos) | Centro de control con la página de ajustes del dispositivo elegido en la sección General |
| «Centro de control...» (bandeja, menú, Ctrl/Cmd+Shift+D) | Centro de control, lista de dispositivos |
| Ajustes del dispositivo desde el icono de engranaje de la tarjeta | su página de ajustes, sección General |
| Pantalla / Audio / Inicio desde un atajo contextual (por ejemplo, desde Inicio «Más ajustes...») | la sección correspondiente |

### 10.4 Iconos añadidos a la lista de 4.7

| Nombre | Descripción |
|---|---|
| volume | altavoz con dos ondas |
| monitor | monitor de escritorio con peana |
| language | globo terráqueo de líneas (meridianos y paralelos) |
| power | círculo abierto arriba con una línea vertical |
| battery-charging | batería con rayo |
| signal | cuatro barras crecientes (cobertura móvil) |

## 11. Botón «Inicio» en la barra de la ventana principal

En la cabecera de contenido (6.1) los botones de modo de transmisión se agrupan en un control segmentado
`FupSegmented` de dos segmentos de solo icono: `phone` («Pantalla del dispositivo», `actionCast_main_screen`) y
`monitor` («Escritorio virtual», `actionCast_virtual_desktop_size_screen`); son exclusivos, como las acciones
marcables de hoy. A su derecha, separado por 12, el botón de Inicio:

```
  Pixel 7                   [phone|monitor]  [ ▦ ]  [↻]  [⌕ Buscar aplicaciones ]
  ● Conectado · 82 %        modos               Inicio  actualizar
```

- Botón `FupButton` secundario de solo icono, 28 x 28, radio 8, icono `grid` de 20 (`label`). Es una
  acción nueva, `actionHome`.
- Tooltip: «Abrir Inicio de este dispositivo (%1)» con el atajo (`home.header.tip`); `accessibleName` «Inicio».
- Atajo: Ctrl+Shift+H (Cmd+Shift+H en macOS), ya definido; el mismo atajo se muestra en el menú Dispositivos
  («Abrir Inicio»).
- Estado: deshabilitado sin dispositivo seleccionado; con dispositivo sin conexión sigue activo (abre Inicio
  con el aviso de sin conexión, 7.3 de `design_desktop_ui.md`). Con la ventana de Inicio abierta, el botón se
  muestra pulsado fijo (relleno `tint(accent)`) y volver a pulsarlo la cierra.
- Foco y orden de tabulación: modos, Inicio, actualizar, búsqueda.
- Orden en la barra de herramientas heredada (Windows y Linux, donde se conserva `QToolBar`): recargar,
  separador, modos, Inicio, separador, audio, notificaciones, ajustes del dispositivo. Mismo icono y tooltip.

## 12. App Android compañera (MainActivity) rediseñada

Objetivo: abrirla una vez, entender en dos segundos si todo está bien y, si no, que un único botón lleve de la
mano por lo que falta. Compose con Material 3, solo vistas ya disponibles (sin librerías nuevas): `Scaffold`,
`LazyColumn`, `Card`, `Button`/`FilledTonalButton`/`TextButton`, `Icon`, `ModalBottomSheet` (opcional). Tema
propio (`FupTheme`) que sustituye al actual en `ui/theme/` (`Color.kt`, `Theme.kt`, `Type.kt`): sin color
dinámico (identidad estable y contraste verificado), esquema claro y oscuro según el sistema.

### 12.1 Fundamentos

| Rol | Claro | Oscuro |
|---|---|---|
| primary | #0A6CE0 | #4DA3FF |
| onPrimary | #FFFFFF | #00213F |
| primaryContainer | #D6E8FF | #123A66 |
| onPrimaryContainer | #002B57 | #D6E8FF |
| background | #F6F6F8 | #121214 |
| surface (tarjetas) | #FFFFFF | #1E1E20 |
| surfaceVariant (relleno de iconos y chips) | #EDEDF0 | #2B2B2E |
| onSurface | #1D1D1F | #F5F5F7 |
| onSurfaceVariant | #626268 | #A1A1A8 |
| outline (contornos de 1 dp) | #D9D9DE | #3A3A3E |
| success | #1B8A41 | #4BD97A |
| successContainer | #DDF3E4 | #12351E |
| warning | #B25E00 | #FFB340 |
| warningContainer | #FFEBD0 | #3D2A0A |
| error | #C62828 | #FF6B63 |
| errorContainer | #FCE0DE | #4A1613 |

Contrastes: texto `onSurface` sobre `surface` 15:1 o más; `onSurfaceVariant` sobre `surface` 5:1 o más; botón
primario `onPrimary` sobre `primary` 4,5:1 o más. Escala de 4 dp; márgenes 16 dp; separación entre tarjetas 12 dp;
radio de tarjetas 20 dp con contorno de 1 dp (`outline`) y sin sombra; botones de píldora (radio completo),
altura 40 dp (48 dp el principal fijo); zona táctil mínima 48 dp; iconos 24 dp (20 dp en chips).

Tipografía (fuente del sistema, sp): título de pantalla 28/34 SemiBold; título de tarjeta 18/24 SemiBold;
título de fila 16/22 Medium; cuerpo 14/20 Regular; pie y etiqueta 12/16 Medium. Respeta el tamaño de fuente del
sistema (todo en sp, sin alturas fijas en filas de texto).

Movimiento: `spring(dampingRatio = 1f, stiffness = 320f)` por defecto y `spring(dampingRatio = 0.8f,
stiffness = 440f)` para entradas; ambos desactivados (fundido de 150 ms) si la escala de animaciones del
sistema es 0.

### 12.2 Estructura de pantalla

```
+---------------------------------------+   360 dp de ancho (ejemplo)
|  [icono 56 dp]  FUP                   |   cabecera: 16 dp de margen
|                 Tu teléfono, en tu    |
|                 escritorio.           |
|                                       |
|  +---------------------------------+  |   tarjeta de estado (héroe)
|  | (✓) Emparejado                  |  |
|  |     Conectado a «MacBook de ...»|  |
|  +---------------------------------+  |
|                                       |
|  Permisos                             |   título de sección 14 sp semibold
|  +---------------------------------+  |
|  | (🔔) Acceso a notificaciones    |  |
|  |      Para enviar las...  [Permitir]|
|  |---------------------------------|  |
|  | (🔕) Notificaciones de FUP      |  |
|  |      ...                [Permitir]|
|  |---------------------------------|  |
|  | (📞) Teléfono y llamadas (Opc.) |  |
|  |      ...                [Permitir]|
|  |---------------------------------|  |
|  | (🔋) Batería sin restricciones  |  |
|  |      ...                [Ajustar]|
|  |---------------------------------|  |
|  | (🖥) Pantalla del escritorio    |  |
|  |      ... (Opc.)         [Permitir]|
|  +---------------------------------+  |
|                                       |
|  Conexión con el ordenador            |
|  +---------------------------------+  |
|  | (⚡) Depuración por USB  Activada|  |
|  |      ¿Cómo se activa?           |  |
|  |---------------------------------|  |
|  | (🔗) Escritorio    Conectado    |  |
|  +---------------------------------+  |
|                                       |
|  Versión 1.1.0 · Desemparejar         |
|                                       |
|  [      Continuar configuración     ] |   botón fijo inferior (si falta algo)
+---------------------------------------+
```

- `Scaffold` sin barra superior de Material; título propio en la lista (se desplaza con el contenido). Estado
  de la barra del sistema transparente con iconos adaptados al tema; contenido con `WindowInsets.safeDrawing`.
- Botón fijo inferior «Continuar configuración» (`Button` de 48 dp, ancho completo menos 32 dp, 16 dp sobre el
  borde inferior, sobre el panel con degradado de `background` a transparente de 24 dp). Visible solo si falta
  un permiso necesario o recomendado; al terminar, se desliza hacia abajo y desaparece.
- Tabletas y pantallas anchas: la columna se limita a 560 dp de ancho y se centra.

### 12.3 Tarjeta de estado de emparejamiento

Un único estado a la vez (de `Pairing.state` y `Pairing.probed`). Círculo de 48 dp (`tint` del color del
estado) con el icono, título 18 sp, detalle 14 sp y, si procede, acción de texto a la derecha.

| Estado | Icono y color | Título | Detalle | Acción |
|---|---|---|---|---|
| Sin comprobar (`probed` falso) | `sync` `onSurfaceVariant` | Buscando tu escritorio... | Conecta el cable USB y abre FUP en tu ordenador. | ninguna |
| `UNPAIRED` | `link_off` `warning` | Sin emparejar | Abre FUP en tu ordenador y empareja este teléfono. | Cómo hacerlo (abre ayuda en hoja) |
| `PENDING` | `hourglass` `primary` | Emparejando... | Mantén el teléfono desbloqueado y conectado. | ninguna |
| `PAIRED` con canal activo | `check_circle` `success` | Emparejado | Conectado a «%s». | Desemparejar (texto, con confirmación) |
| `PAIRED` sin canal | `sync_problem` `warning` | Reconectando... | El teléfono está emparejado y vuelve a conectarse solo. | Reintentar ahora |
| `LEGACY` | `info` `warning` | Versión antigua del escritorio | Actualiza FUP en tu ordenador para usar botones de notificación y llamadas. | ninguna |

Transición entre estados: fundido cruzado de 150 ms del icono y de los textos; el círculo cambia de color con un
fundido; altura de la tarjeta animada con el resorte por defecto.

### 12.4 Flujo guiado de permisos

Cinco filas; cada una con círculo de 40 dp (`surfaceVariant`; verde `successContainer` al concederse), icono, título 16 sp,
descripción 14 sp (máximo 2 líneas), etiqueta «Opcional» o «Recomendado» (chip de 20 dp de alto) y acción a la
derecha. Alto mínimo de fila 72 dp.

| # | Permiso | Obligatorio | Cómo se concede | Cómo se detecta | Texto de la acción |
|---|---|---|---|---|---|
| 1 | Acceso a notificaciones (`NotificationListenerService`) | Sí | `Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS` | `NotificationManagerCompat.getEnabledListenerPackages` | Permitir |
| 2 | Notificaciones de FUP (`POST_NOTIFICATIONS`, Android 13+) | Recomendado (para avisos propios) | diálogo del sistema; si se deniega dos veces, `Settings.ACTION_APP_NOTIFICATION_SETTINGS` | `checkSelfPermission` | Permitir / Abrir ajustes |
| 3 | Teléfono y llamadas (`READ_PHONE_STATE`, `ANSWER_PHONE_CALLS`, `READ_CALL_LOG` según use `CallMonitor` y `CallControl`) | No (solo para ver y contestar llamadas en el ordenador) | diálogo del sistema (los permisos del grupo juntos) | `checkSelfPermission` de todos | Permitir / Abrir ajustes |
| 4 | Sin restricciones de batería (`ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS`) | Recomendado (evita que el sistema cierre FUP) | intento directo si el fabricante lo admite; si no, `ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS` | `PowerManager.isIgnoringBatteryOptimizations` | Ajustar |
| 5 | Mostrar sobre otras apps (`SYSTEM_ALERT_WINDOW`, `ACTION_MANAGE_OVERLAY_PERMISSION`) | No (solo para el escritorio de FUP, sección 13) | pantalla de ajustes del sistema | `Settings.canDrawOverlays` | Permitir |

Aviso de seguridad del permiso 5: es el único que no se pide a quien no usa el escritorio (la fila solo aparece
si el escritorio de FUP se ha usado alguna vez o el ordenador lo solicita por el canal).

Comportamiento del botón fijo «Continuar configuración»:

1. Elige el primer permiso pendiente por orden de la tabla (obligatorios antes que recomendados, los opcionales
   no se ofrecen en el flujo; se hacen desde su fila).
2. Antes de abrir el ajuste del sistema muestra una hoja inferior (`ModalBottomSheet`, una sola vez por permiso)
   de 280 dp con el icono, el título «Permitir …» y una frase de por qué; botón principal «Continuar» y
   secundario «Ahora no». La hoja explica el camino real: por ejemplo «En la lista, busca FUP y activa el
   interruptor».
3. Al volver (`onResume`) se vuelve a comprobar todo; la fila concedida se marca con una marca que se dibuja
   sola y un destello de 300 ms (pulso de escala 1,0 a 1,06 y de vuelta), y el flujo pasa al siguiente.
4. «Ahora no» deja el permiso pendiente y pasa al siguiente; el estado de la tarjeta de estado y el botón
   siguen reflejando lo que falte.
5. Si lo único que queda es opcional, el botón desaparece y la pantalla muestra el estado «Todo listo».

Fila de depuración USB (información, no es un permiso): icono `usb`, título «Depuración por USB», estado
«Activada» (`success`) o «Desactivada» (`warning`) según `Settings.Global.ADB_ENABLED`; si está desactivada, el
detalle muestra los pasos y un botón «Abrir opciones de desarrollador»
(`Settings.ACTION_APPLICATION_DEVELOPMENT_SETTINGS`); con «¿Cómo se activa?» se abre una hoja con los tres pasos
de `ob.phone.s1` a `ob.phone.s3`. Para Xiaomi, Redmi y POCO se muestra además la pista de «Instalar vía USB»
(`Build.MANUFACTURER`, comparación sin distinguir mayúsculas).

Estados vacíos y de error: sin permisos concedidos, la tarjeta de estado nunca muestra «Emparejado» como éxito
total; la cabecera cambia a «Falta poco» (`app.header.pending`) con el contador «2 de 5». Con todo concedido y
emparejado: «Todo listo» y sin botón fijo. Al denegar un permiso de forma definitiva, el botón de la fila pasa a
«Abrir ajustes» y el texto explica el siguiente paso.

Depuración: en builds de depuración aparece al final una tarjeta «Solo depuración» con el botón existente
(crear notificación de prueba) y el estado de acceso; en release no hay nada (el stub `DebugTools` no cambia).

### 12.5 Textos de la app Android (`res/values/strings.xml`, nombres de recurso)

El inglés es el archivo fuente; el resto con `trla en es app/src/main/res`.

| Recurso | Español | English |
|---|---|---|
| app_tagline | Tu teléfono, en tu escritorio. | Your phone, on your desktop. |
| app_header_pending | Falta poco | Almost there |
| app_header_progress | %1$d de %2$d | %1$d of %2$d |
| app_header_ready | Todo listo | All set |
| pair_title_probing | Buscando tu escritorio... | Looking for your desktop... |
| pair_body_probing | Conecta el cable USB y abre FUP en tu ordenador. | Connect the USB cable and open FUP on your computer. |
| pair_title_unpaired | Sin emparejar | Not paired |
| pair_body_unpaired | Abre FUP en tu ordenador y empareja este teléfono. | Open FUP on your computer and pair this phone. |
| pair_title_pending | Emparejando... | Pairing... |
| pair_body_pending | Mantén el teléfono desbloqueado y conectado. | Keep the phone unlocked and connected. |
| pair_title_paired | Emparejado | Paired |
| pair_body_paired | Conectado a «%1$s». | Connected to «%1$s». |
| pair_title_reconnecting | Reconectando... | Reconnecting... |
| pair_body_reconnecting | El teléfono está emparejado y vuelve a conectarse solo. | The phone is paired and reconnects on its own. |
| pair_title_legacy | Versión antigua del escritorio | Old desktop version |
| pair_body_legacy | Actualiza FUP en tu ordenador para usar botones de notificación y llamadas. | Update FUP on your computer to use notification buttons and call controls. |
| pair_action_how | Cómo hacerlo | How to do it |
| pair_action_retry | Reintentar ahora | Retry now |
| pair_action_unpair | Desemparejar | Unpair |
| pair_unpair_title | ¿Desemparejar este teléfono? | Unpair this phone? |
| pair_unpair_body | Dejarás de ver sus notificaciones en el ordenador hasta que lo emparejes de nuevo. | You will stop seeing its notifications on the computer until you pair it again. |
| section_permissions | Permisos | Permissions |
| section_connection | Conexión con el ordenador | Connection to the computer |
| perm_tag_optional | Opcional | Optional |
| perm_tag_recommended | Recomendado | Recommended |
| perm_action_allow | Permitir | Allow |
| perm_action_adjust | Ajustar | Adjust |
| perm_action_open_settings | Abrir ajustes | Open settings |
| perm_notif_access_title | Acceso a notificaciones | Notification access |
| perm_notif_access_body | Para enviar las notificaciones de tu teléfono al ordenador. | To send your phone's notifications to the computer. |
| perm_notif_access_sheet | En la lista, busca FUP y activa el interruptor. | In the list, find FUP and turn on the switch. |
| perm_post_title | Notificaciones de FUP | FUP notifications |
| perm_post_body | Para avisarte si algo deja de funcionar. | To tell you if something stops working. |
| perm_phone_title | Teléfono y llamadas | Phone and calls |
| perm_phone_body | Para ver y contestar llamadas desde el ordenador. | To see and answer calls from the computer. |
| perm_battery_title | Sin restricciones de batería | No battery restrictions |
| perm_battery_body | Evita que el sistema cierre FUP en segundo plano. | Stops the system from closing FUP in the background. |
| perm_overlay_title | Pantalla del escritorio | Desktop screen |
| perm_overlay_body | Para dibujar la barra de tareas del escritorio de FUP. | To draw the FUP desktop taskbar. |
| perm_sheet_title | Permitir «%1$s» | Allow «%1$s» |
| perm_sheet_continue | Continuar | Continue |
| perm_sheet_later | Ahora no | Not now |
| perm_continue_setup | Continuar configuración | Continue setup |
| usb_title | Depuración por USB | USB debugging |
| usb_on | Activada | On |
| usb_off | Desactivada | Off |
| usb_how | ¿Cómo se activa? | How do I turn it on? |
| usb_open_dev | Abrir opciones de desarrollador | Open developer options |
| usb_xiaomi | En Xiaomi, Redmi y POCO activa también «Instalar vía USB» en Opciones de desarrollador. | On Xiaomi, Redmi and POCO also turn on «Install via USB» in Developer options. |
| link_title | Escritorio | Desktop |
| link_connected | Conectado | Connected |
| link_searching | Buscando | Looking |
| about_version | Versión %1$s | Version %1$s |
| debug_card_title | Solo depuración | Debug only |

Los textos de la hoja de ayuda de depuración por USB reutilizan en la app los de `ob.phone.s1` a `ob.phone.s3`
(copiados a `strings.xml` como `usb_step_1`, `usb_step_2` y `usb_step_3`).

## 13. Escritorio de FUP (shell de la pantalla virtual)

Por qué existe: Redmi/MIUI no tiene modo escritorio y, en el emulador de Android 17, tocar un icono de la barra
de tareas nativa no abre la app en la pantalla virtual (hallazgo 5b del plan: el shell del sistema falla al crear
el «desk»; `am start --display N` sí funciona). Decisión: FUP dibuja su propio escritorio en la pantalla virtual
para todos los dispositivos, y las apps se abren desde el escritorio del ordenador con `adb shell am start
--display N`, nunca desde el sistema del teléfono.

Lo que sigue define aspecto, tamaños y comportamiento visual; la mecánica (qué tipo de ventana lo dibuja y cómo
se encaja el área de las apps) la decide y verifica valeria-F. El diseño no depende de ello: son dos superficies
de altura fija (barra de estado arriba, barra de tareas abajo) y un panel de Inicio.

### 13.1 Pantalla de referencia

Pantalla virtual de 1440 x 932 px a 220 dpi: densidad 1,375 (220 / 160). En dp: 1047 x 678. Todas las medidas
son en dp (`.dp`) y los textos en sp (con la escala de fuente 1,0 del escritorio; si el sistema la cambia, los sp
la siguen). Para otras densidades todo escala por dp. Área de apps = 678 - 28 - 56 = 594 dp de alto.

### 13.2 Colores (hex ARGB para Compose; opacidad incluida)

| Elemento | Oscuro | Claro |
|---|---|---|
| Barras (estado y tareas) | #D9161618 | #D9F6F6F8 |
| Panel de Inicio | #EB1E1E20 | #EBFFFFFF |
| Texto principal | #F5F5F7 | #1D1D1F |
| Texto secundario | #A1A1A8 | #626268 |
| Acento | #4DA3FF | #0A6CE0 |
| Hover (mouse) | #14FFFFFF | #0F000000 |
| Pulsado | #24FFFFFF | #1F000000 |
| Separador | #1AFFFFFF | #1A000000 |
| Indicador de app abierta | #4DA3FF | #0A6CE0 |
| Éxito / aviso / error (estado de batería, avisos) | #4BD97A / #FFB340 / #FF6B63 | #1B8A41 / #B25E00 / #C62828 |

Tema: el ordenador envía `theme` (`light` o `dark`) al abrir el escritorio y cada vez que cambia, para que
coincida con el del ordenador; si no llega, se usa el de la pantalla virtual. Desenfoque de fondo solo si
`WindowManager.isCrossWindowBlurEnabled()` (Android 12 o posterior) con 24 dp; si no, las barras quedan en el
color con transparencia indicado (sin desenfoque). Con «reducir transparencia» (`Settings.Global`), las barras
pasan a opacidad plena (#161618 y #F6F6F8) y el panel a #1E1E20 y #FFFFFF.

### 13.3 Barra de estado (arriba)

Altura 28 dp, ancho completo, no interactiva.

```
+----------------------------------------------------------------------------------+
| 14:32  mié 17 dic                                         (🔗) ▂▄▆ wifi  🔋 82 % |  28 dp
+----------------------------------------------------------------------------------+
  izquierda: padding 16                                            derecha: padding 16
```

- Izquierda: hora `14:32` en 14 sp Medium (formato del sistema, 24 h o 12 h) y fecha corta `mié 17 dic` en 12 sp
  `secondary`, separadas por 8 dp.
- Derecha, de derecha a izquierda con 12 dp de separación: batería (icono de 16 dp con relleno proporcional y
  porcentaje en 12 sp; rayo cuando carga; icono más texto, nunca solo color), conectividad (Wi-Fi o cobertura
  móvil, 16 dp), enlace con el ordenador (icono `link`, 16 dp, `success` si el canal está activo, `secondary` si
  no).
- Datos: `BatteryManager`, `ConnectivityManager`, hora del sistema, estado de `CommandSocket`.

### 13.4 Barra de tareas (abajo)

Altura 56 dp. Botones de 48 x 48 dp con icono de 28 dp (24 dp el de Inicio), radio 12 dp, separación 4 dp,
margen lateral 8 dp. Sin texto: el nombre aparece en un tooltip de 12 sp tras 500 ms de hover.

```
+----------------------------------------------------------------------------------+
| [◈]  [⌂] │ [chrome][notas][mapas]  [cámara]•  [ajustes]•                          |  56 dp
+----------------------------------------------------------------------------------+
   |     |   separador 1 x 24 dp
   |     Escritorio (Home): trae el escritorio al frente
   Inicio (abre el panel de apps)
        pinned apps                       apps abiertas en este escritorio (con indicador)
```

- Orden: Inicio (icono de FUP), Escritorio (`home`), separador, apps fijadas, apps abiertas que no están fijadas.
- Indicador de app abierta: barra de 16 x 3 dp (24 dp si es la app activa) a 3 dp del borde inferior, color de
  acento, radio 2 dp, desplazándose con resorte.
- Estados de un botón: reposo transparente; hover relleno de hover (radio 12); pulsado relleno de pulsado y
  escala 0,96; enfocado (teclado o D-pad) anillo de 2 dp de acento a 2 dp de separación; deshabilitado 40 % de
  opacidad. Cursor tipo mano no existe en Android; el hover solo se ve si scrcpy envía los eventos de ratón.
- Clic en una app: si no está abierta, el escritorio del ordenador la abre con `am start --display N` (el
  shell envía la orden por el canal `launch_on_display`) y el botón muestra un punto de «abriendo» que respira
  (opacidad 0,4 a 1 en 1,2 s) hasta que aparece la tarea o pasan 5 s; si falla, un aviso de 12 sp encima de la barra
  («No se pudo abrir %s.») durante 4 s. Si ya está abierta, la trae al frente. Clic en la app activa no hace nada.
- Clic derecho o pulsación larga en una app: menú de 3 entradas («Abrir», «Fijar en el escritorio» /
  «Quitar de fijadas», «Cerrar» si está abierta) de 200 dp de ancho, radio 12 dp, mismas reglas de estados.
- Escritorio (`home`): trae el shell al frente y deja las demás tareas atrás sin cerrarlas.
- Las fijadas son las mismas que las de Inicio del ordenador (`launchpadPinned` del dispositivo); un cambio en
  un lado se refleja en el otro. Máximo 12 fijadas; si no caben en el ancho, se agrupan en un botón `more` con
  un desplegable.

### 13.5 Panel de Inicio (menú Inicio)

Mismo aspecto que la Cuadrícula grande de Inicio del ordenador, adaptada al escritorio del teléfono (decisión:
una sola gramática visual para que parezca el mismo producto).

```
+-----------------------------------------------------------+
|  [🔍 Buscar aplicaciones                               ]  |  búsqueda 44 dp, radio 12
|                                                           |
|  Fijadas                                                  |  13 sp semibold, secondary
|  [chrome ] [notas ] [mapas ] [cámara] [ajustes]           |  celdas 104 x 104
|  [ ...   ] [ ...  ]                                       |
|                                                           |
|  Todas las apps                                           |
|  [ icono ] [ icono ] [ icono ] [ icono ] [ icono ]        |
|   Agenda    Ajustes   Cámara    Chrome    Chat            |  etiqueta 13 sp, una línea, elipsis
|  ...  (se desplaza)                                       |
|-----------------------------------------------------------|
|  [📱] Pixel 7                                    [⏻ Cerrar] |  pie 56 dp
+-----------------------------------------------------------+
   560 x 560 dp, radio 20, margen 8 al borde izquierdo y a la barra de tareas
```

- Tamaño 560 x 560 dp (máximo el alto del área de apps menos 16), anclado en la esquina inferior izquierda
  sobre la barra de tareas, a 8 dp de ambos. Relleno interior 20 dp.
- Búsqueda: altura 44 dp, radio 12 dp, relleno `hover` (más claro que el panel), icono de lupa de 20 dp, texto
  de 15 sp, marcador `secondary`; foco automático al abrir; teclado físico (el escritorio se maneja con ratón y
  teclado del ordenador a través de scrcpy). Filtra sin distinguir mayúsculas ni tildes; Intro abre la primera
  coincidencia; Esc cierra.
- Rejilla: 5 columnas, celdas de 104 x 104 dp (icono de 48 dp, etiqueta 13 sp Medium, una línea con elipsis,
  separación 8 dp). Cada celda: reposo transparente, hover y pulsado como los de la barra, radio 14 dp, anillo
  de foco de 2 dp. Primero «Fijadas» (hasta 10, dos filas) y debajo «Todas las apps» en orden alfabético
  (`Collator` del idioma) en una `LazyVerticalGrid`; con búsqueda se oculta «Fijadas» y queda una sola rejilla de
  resultados.
- Pie: 56 dp, línea fina superior; a la izquierda el icono del dispositivo (24 dp) y su nombre en 14 sp
  (el nombre que se da en el Centro de control, enviado por el ordenador); a la derecha el botón «Cerrar
  escritorio» (icono `power`, 40 dp) que abre una confirmación pequeña (hoja de 320 dp con los botones
  «Cancelar» y «Cerrar escritorio») antes de enviar la orden de cierre.
- Abrir una app desde aquí cierra el panel y sigue la misma ruta de lanzamiento que la barra de tareas
  (`launch_on_display`), mostrando el punto de «abriendo» en la barra.
- Animación de apertura: el panel crece desde el botón de Inicio (escala 0,96 a 1, desplazamiento vertical de
  16 dp a 0 y opacidad de 0 a 1) con `spring(dampingRatio = 0.8f, stiffness = 440f)`; el cierre es el camino
  inverso y se completa en 180 ms. Movimiento reducido (escala de animación 0): fundido de 150 ms.
- Estados: cargando la lista de apps (esqueleto de 15 celdas con rectángulos de 48 dp y barras de 12 sp, fundido
  de 150 ms al llegar), vacía («No hay apps todavía.»), sin resultados («Sin resultados para «%s»»). El panel se
  cierra con Esc, con clic fuera, con el botón de Inicio o al abrir una app.

### 13.6 Datos y mensajes

- La lista de apps, las fijadas y el nombre del dispositivo vienen del ordenador (fuente única) por el canal
  WebSocket existente; el escritorio no consulta `PackageManager` por su cuenta salvo para los iconos (que
  también llegan del ordenador cuando faltan).
- Mensajes nuevos del canal (valeria-F los define; el diseño los nombra para alinear): `desktop_state`
  (apps abiertas, tarea activa), `launch_on_display` (paquete, actividad, tema), `desktop_close`.
- Lo que no se hace en esta fase: widgets, notificaciones propias en el escritorio, cambio de fondo de
  pantalla (se usa `background` plano; el fondo del escritorio es el color de la barra al 100 % sin degradado),
  arrastrar y soltar, menú de bandeja del sistema.

### 13.7 Textos del escritorio (`res/values/strings.xml`)

| Recurso | Español | English |
|---|---|---|
| desktop_start | Menú de aplicaciones | Apps menu |
| desktop_home | Mostrar el escritorio | Show desktop |
| desktop_search | Buscar aplicaciones | Search apps |
| desktop_pinned | Fijadas | Pinned |
| desktop_all | Todas las apps | All apps |
| desktop_empty | No hay apps todavía. | No apps yet. |
| desktop_no_results | Sin resultados para «%1$s» | No results for «%1$s» |
| desktop_open | Abrir | Open |
| desktop_pin | Fijar en el escritorio | Pin to desktop |
| desktop_unpin | Quitar de fijadas | Unpin |
| desktop_close_app | Cerrar | Close |
| desktop_launching | Abriendo %1$s... | Opening %1$s... |
| desktop_launch_fail | No se pudo abrir %1$s. | Could not open %1$s. |
| desktop_close_title | ¿Cerrar el escritorio? | Close the desktop? |
| desktop_close_body | Se cerrarán las apps abiertas en esta pantalla. | Apps open on this screen will close. |
| desktop_close_confirm | Cerrar escritorio | Close desktop |
| desktop_more | Más aplicaciones | More apps |
| desktop_battery | Batería %1$d %% | Battery %1$d%% |
| desktop_battery_charging | Batería %1$d %%, cargando | Battery %1$d%%, charging |
| desktop_link_on | Conectado al ordenador | Connected to the computer |
| desktop_link_off | Sin conexión con el ordenador | Not connected to the computer |

## 14. Carpeta de lanzadores en macOS

Ruta: `~/Applications/Apps de FUP/<nombre del dispositivo>/<App>.app` (sustituye a `~/Applications/FUP` y a
`menu.launcher.place.mac`; el texto pasa a «la carpeta Aplicaciones/Apps de FUP/%1»). El nombre del dispositivo
sale de `DeviceProfiles::displayName` (7.4 y 8.6 de `design_desktop_ui.md`). Dentro de cada carpeta de
dispositivo: los lanzadores de apps y «Apps de <nombre>.app» (el lanzador de Inicio, 7.4).

Reglas de nombre: se aplica `sanitizeFileName` (`/` y `:` pasan a `-`, se recortan espacios, máximo 64
caracteres); si dos dispositivos dan el mismo nombre, el segundo lleva « (2)»; al renombrar el dispositivo se
renombra la carpeta y se reescriben los lanzadores (con la confirmación de 8.5 si había lanzador de Inicio). Con
más de un dispositivo conocido ya no hace falta el sufijo «(nombre del dispositivo)» del lanzador de apps: la
carpeta lo distingue (la regla de 7.4 queda solo para Windows y Linux).

Regla del icono de la carpeta (macOS, `mac_effects::setFolderIcon(path, QImage)` con
`NSWorkspace setIcon:forFile:options:`):

1. Base: el icono genérico de carpeta del sistema (`NSWorkspace iconForFileType:` con `public.folder`, 512 px).
2. Insignia: el icono del dispositivo (preajuste o imagen propia), ya rellenado a cuadrado con
   `padToSquare`, a un 50 % del ancho de la carpeta, centrado en horizontal y en el 56 % del alto (por encima de
   la pestaña), sin sombra. Para el preajuste, glifo en `label` sobre cuadrado redondeado `fill` al 14 %.
3. Carpeta superior «Apps de FUP»: mismo método con el glifo propio de la carpeta (`app/imgs/folder_glyph.png`,
   recurso `:/folder_glyph`, portátil + móvil + Android recortado a cuadrado) a un 62 % del ancho, centrado en
   horizontal y al 42 % del alto desde abajo. Va grabado (`engraved`), como las carpetas de Chrome y Parallels:
   la silueta es una cavidad en la cara de la carpeta, con borde de luz blanco (90 %) en el borde inferior, cuerpo
   azul oscuro (50 %), detalle original al 25 % y sombra interior en el borde superior (la luz viene de arriba).
   Se escribe una vez por ejecución de la app.

   Calado del móvil: el móvil (`app/imgs/folder_glyph_phone.png`, recurso `:/folder_glyph_phone`, misma trama
   cuadrada que el glifo) se recorta de la cavidad del portátil con una franja de separación (1/70 del lado) y
   forma su propia abertura poco profunda: cuerpo al 16 %, sombra interior al 45 %, borde de luz inferior y la
   cámara del glifo al 35 %. El portátil y el Android quedan como la cavidad profunda. Así el móvil se lee como
   una ventana al color de la carpeta y se distingue del fondo.
4. Se actualiza al cambiar el icono o el nombre del dispositivo y se quita (`setIcon:nil`) al borrar la carpeta
   vacía.
5. Consejo en la interfaz (una vez, tras crear el primer lanzador): se puede arrastrar la carpeta del
   dispositivo al Dock; el sistema la muestra como pila con los iconos de las apps (`dock.stack.tip`).

Windows: subcarpeta «Apps de FUP\<nombre>» en el menú Inicio con `desktop.ini` e icono; Linux: archivo
`.directory` con `Icon=`. Sin verificar en estos dos sistemas (como los escritores actuales).

## 15. Cambios a lo anterior, fases y textos nuevos de escritorio

### 15.1 Qué sustituye este bloque

- 6.3 (inspector del Centro de control): se sustituye por la página de ajustes del dispositivo de 10.2.
- 6.4 (Ajustes con pestañas Herramientas, Ventanas, Notificaciones, Avanzado): se sustituye por las cuatro
  pestañas globales de 10.1; Ventanas pasa al panel del dispositivo (Pantalla).
- 6.1: el segmentado de modos y el botón de Inicio de la sección 11; la cabecera mantiene el resto.
- 7.4 y `menu.launcher.place.mac`: carpeta de la sección 14.
- Los permisos de la app Android son los mismos de la página «App y permisos» del onboarding (5.7); si se
  añade uno nuevo se añade en los dos sitios.

### 15.2 Fases (añadidos a la sección 7)

| Fase | Añadido |
|---|---|
| 1 (kit) | iconos `volume`, `monitor`, `language`, `power`, `battery-charging`, `signal`; `mac_effects::setFolderIcon` |
| 3 (ventana principal y Ajustes) | `ui/settings_window.{h,cpp}` con las cuatro pestañas globales, segmentado de modos y botón `actionHome` en `main_content`, `Config`: claves nuevas `ui/language`, `checkUpdates`, `toolsManifestUrl` |
| 4 (Inicio, Centro de control, popups) | `ui/control_center/device_settings_page.{h,cpp}` y una clase por sección (`ds_general`, `ds_display`, `ds_audio`, `ds_notifications`, `ds_home`, `ds_advanced`), `Config`: claves por dispositivo de 10.2 |
| 5 (Android compañera, en paralelo con 2 a 4, solo necesita este documento) | `server/.../ui/theme/{Color,Theme,Type}.kt`, `ui/MainScreen.kt`, `ui/PairingCard.kt`, `ui/PermissionRow.kt`, `ui/PermissionFlow.kt`, `ui/UsbDebugRow.kt`, cambios en `MainActivity.kt` y `res/values/strings.xml` (y `values-es`) |
| 6 (escritorio de FUP, valeria-F) | `server/.../desktop/` (barra de estado, barra de tareas, panel de Inicio, tema y estado), mensajes de canal y `Device.cpp` (`launch_on_display`) |

Propiedad disjunta: la fase 5 y la 6 no tocan archivos del escritorio; la 6 solo comparte con la 5 el tema
(`FupTheme` de Android, de la fase 5, que la fase 6 reutiliza con los valores de 13.2).

### 15.3 Textos nuevos de escritorio (ids `tr()`)

| id | Español | English (texto fuente) |
|---|---|---|
| set.tab.general | General | General |
| set.language | Idioma | Language |
| set.language.auto | Automático | Automatic |
| set.language.note | El cambio de idioma se aplica al reiniciar FUP. | The language change applies when FUP restarts. |
| set.launch_login | Abrir FUP al iniciar sesión | Open FUP at login |
| set.check_updates | Buscar actualizaciones de las herramientas | Check for tools updates |
| set.defaults.title | Valores por defecto de los dispositivos | Device defaults |
| set.defaults.note | Cada dispositivo puede cambiarlos en el Centro de control. | Each device can change them in the Control center. |
| set.auth_enforce | Exigir emparejamiento | Require pairing |
| set.auth_enforce.note | Los teléfonos sin emparejar no podrán enviar notificaciones. | Phones that are not paired will not be able to send notifications. |
| set.reset_default | Usar el valor general | Use the general value |
| set.badge.general | General | General |
| ds.back | Dispositivos | Devices |
| ds.section.general | General | General |
| ds.section.display | Pantalla | Display |
| ds.section.audio | Audio | Audio |
| ds.section.notifications | Notificaciones y llamadas | Notifications and calls |
| ds.section.home | Inicio | Home |
| ds.section.advanced | Avanzado | Advanced |
| ds.display.windows | Ventanas | Windows |
| ds.display.size | Tamaño de pantalla virtual | Virtual screen size |
| ds.display.dpi | DPI | DPI |
| ds.display.dpi.auto | Automático | Automatic |
| ds.display.perapp | Tamaño por aplicación | Size per app |
| ds.display.perapp.add | Agregar aplicación... | Add app... |
| ds.display.perapp.pick | Elige una aplicación | Choose an app |
| ds.display.perapp.size | Tamaño de ventana de %1 | Window size for %1 |
| ds.audio.forward | Reenviar el audio del teléfono | Forward the phone's audio |
| ds.audio.listen | Escuchar llamadas (experimental) | Listen to calls (experimental) |
| ds.notif.show | Mostrar las notificaciones de este teléfono | Show this phone's notifications |
| ds.calls.show | Mostrar las llamadas | Show calls |
| ds.adv.reconnect | Reconectar automáticamente al conectar el cable | Reconnect automatically when the cable is connected |
| ds.adv.danger | Zona delicada | Danger zone |
| home.header.tip | Abrir Inicio de este dispositivo (%1) | Open this device's Home (%1) |
| home.header.action | Abrir Inicio | Open Home |
| modes.screen | Pantalla del dispositivo | Device screen |
| modes.desktop | Escritorio virtual | Virtual desktop |
| dock.stack.tip | Arrastra la carpeta de este dispositivo al Dock y verás sus apps como una pila. | Drag this device's folder to the Dock to see its apps as a stack. |
| menu.launcher.place.mac | la carpeta Aplicaciones/Apps de FUP/%1 | the Applications/FUP Apps/%1 folder |
