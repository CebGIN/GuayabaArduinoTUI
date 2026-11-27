# Especificación de adiciones genéricas a GuayabaTUIEngine

**Estado:** borrador de implementación  
**Ámbito:** motor GuayabaTUIEngine  
**Objetivo:** definir adiciones reutilizables para cualquier interfaz TUI, sin lógica de dominio ni dependencias de una aplicación concreta.

---

## 1. Alcance y principios

Esta especificación describe únicamente componentes genéricos que pueden vivir dentro de GuayabaTUIEngine.

Toda adición debe cumplir:

- C++17, sin dependencias externas.
- Compatibilidad Linux y Windows.
- Ninguna cabecera de plataforma alcanzable desde `include/`.
- Respeto de las reglas existentes de ownership, `NodeRef`, `Script`, señales y orden de frame.
- Cambios aditivos siempre que sea posible; el comportamiento actual no debe alterarse por defecto.
- Pruebas headless en `tests/`, con el mismo estilo de `assert()` del proyecto.
- Documentación en español en `README.md`.
- Los nodos nuevos que sobrescriban `update`, `draw` o `update_layout` deben terminar llamando a la implementación base correspondiente.

No forman parte de esta especificación:

- Lectura de métricas del sistema operativo.
- Gestión de procesos o límites de recursos.
- Lógica de concurrencia, benchmarks o experimentos.
- Persistencia de datos de una aplicación.
- Formatos de archivo propios de un dominio.

## 2. Escala de complejidad

| Nivel | Significado |
|---|---|
| **S — Baja** | Un nodo o función acotada. Poco o ningún impacto transversal. |
| **M — Media** | Varias clases o cambios en layout, entrada o dibujo. Requiere pruebas específicas. |
| **L — Alta** | Cambio transversal, nuevo subsistema o impacto en varias capas del motor. Requiere diseño cuidadoso y pruebas amplias. |

## 3. Resumen

| ID | Adición | Categoría | Complejidad | Fase | Depende de |
|---|---|---|---|---|---|
| CORE-01 | Visibilidad de subárbol | Core | M | 1 | — |
| CORE-02 | Llamadas diferidas seguras | Core | M | 1 | — |
| CORE-03 | Captura de ratón | Core | M | 1 | — |
| CORE-04 | Ancho real de texto | Core | L | 1 | — |
| CORE-05 | Capa de overlays | Core | L | 3 | CORE-01, CORE-03 |
| NODE-01 | `Table` | Nodos/UI | L | 1 | CORE-04 |
| NODE-02 | `ProgressBar` | Nodos/UI | S | 1 | — |
| NODE-03 | `Spinner` | Nodos/UI | S | 1 | — |
| NODE-04 | `Chart` multi-serie | Nodos/UI | L | 2 | CORE-04 |
| NODE-05 | `CheckBox` | Nodos/UI | S | 1 | — |
| NODE-06 | `SpinBox` | Nodos/UI | M | 2 | — |
| NODE-07 | `OptionButton` | Nodos/UI | M | 3 | CORE-05 |
| NODE-08 | `GridContainer` | Nodos/UI | S | 1 | — |
| NODE-09 | `MarginContainer` | Nodos/UI | S | 1 | — |
| NODE-10 | `TabContainer` | Nodos/UI | M | 2 | CORE-01 |
| NODE-11 | `SplitContainer` | Nodos/UI | M | 2 | CORE-03 |
| NODE-12 | `Timer` | Nodos | S | 1 | — |
| RES-01 | `Theme` | Recursos | L | 3 | — |
| REN-01 | Renderizado diferencial | Renderer | M | 3 | CORE-04 |

Las adiciones diferidas se describen en la sección 9.

---

# 4. Core

## CORE-01 — Visibilidad de subárbol

**Complejidad:** M  
**Dependencias:** ninguna

### Motivación

Permitir que un nodo ocupe un lugar estable en el árbol sin actualizarse, recibir entrada ni dibujarse. Es necesario para pestañas, paneles conmutables, modales y cualquier interfaz con contenido oculto.

### API

En `Node`:

```cpp
void set_visible(bool visible);
bool is_visible() const;
bool is_visible_in_tree() const;
```

`visible` es local al nodo y vale `true` por defecto. `is_visible_in_tree()` devuelve `false` si el nodo o cualquier ancestro está oculto.

### Comportamiento

Un subárbol oculto:

- No ejecuta `update()` ni `Script::on_process()`.
- No ejecuta `update_layout()`.
- No recibe `route_input()` ni `route_unhandled_input()`.
- No se dibuja.
- No aporta a `get_minimum_size()` de su contenedor.
- No participa en el recorrido de foco de `FocusManager`.

Sigue perteneciendo al árbol, conserva nombre, ruta, señales, script y ownership. `on_enter_tree()` y `on_exit_tree()` no cambian de significado.

Al ocultar un subárbol:

- Si un `Control` de ese subárbol tiene el foco, se libera.
- Si un `Control` de ese subárbol tiene captura de ratón, se libera.
- Las conexiones de señales permanecen.

Al volver a mostrarlo:

- Se invalida la caché del subárbol.
- El layout se recalcula en el siguiente frame.
- El rect anterior puede quedar obsoleto mientras el nodo está oculto; no debe usarse para hit-testing.

### Implementación

- Añadir `bool visible = true` a `Node`.
- En `update`, `update_layout`, `route_input`, `route_unhandled_input` y `draw`, retornar temprano cuando `!visible`.
- `Container::get_minimum_size()` y los contenedores derivados deben ignorar hijos no visibles.
- `FocusManager::get_focusable()` debe filtrar por `is_visible_in_tree()`.

### Pruebas

- Nodo oculto no recibe `on_process`.
- Nodo oculto no se dibuja ni recibe entrada.
- Ocultar un padre oculta a sus descendientes.
- Mostrar de nuevo recalcula layout.
- Foco y captura se liberan al ocultar.
- `get_focusable()` no incluye controles ocultos.

---

## CORE-02 — Llamadas diferidas seguras

**Complejidad:** M  
**Dependencias:** ninguna

### Motivación

Permitir que código externo al hilo de UI solicite una acción para el siguiente frame sin mutar el árbol desde otro hilo. El motor sigue sin ser thread-safe para nodos; solo se añade una cola segura de entrada.

### API

En `SceneManager`:

```cpp
using DeferredCall = std::function<void()>;

void call_deferred(DeferredCall call);
```

### Comportamiento

- La cola es thread-safe: cualquier hilo puede llamar a `call_deferred()`.
- Las llamadas se ejecutan en el hilo del bucle de escena, en orden FIFO.
- Se drenan una vez por frame, después de `Input::refresh_input()` y antes de `update_layout()`, para que los cambios de texto, tamaño o datos afecten al layout del mismo frame.
- Las llamadas encoladas durante el drenado se ejecutan en el siguiente frame. El drenado trabaja sobre una copia/swap de la cola para evitar reentrada infinita.
- Fuera del bucle, las llamadas permanecen encoladas hasta que el bucle vuelva a correr.
- Una excepción en una llamada diferida se propaga como cualquier excepción del frame; el guard de restauración de terminal ya existente debe seguir funcionando.
- Las llamadas no se limpian automáticamente al cambiar de escena. El llamador debe capturar `NodeRef` en lugar de punteros crudos.

### Implementación

- `std::mutex` + `std::vector<DeferredCall>` en `SceneManager` o en un componente interno `DeferredQueue`.
- Un swap de la cola bajo mutex antes de ejecutar.
- No ejecutar la cola si no hay escena activa.

### Pruebas

- Orden FIFO.
- Encolar desde un `std::thread` y verificar ejecución en el hilo del bucle.
- Una llamada encolada durante el drenado se ejecuta en el frame siguiente.
- Una excepción no deja la cola bloqueada.

---

## CORE-03 — Captura de ratón

**Complejidad:** M  
**Dependencias:** ninguna

### Motivación

Permitir que un control reciba eventos de ratón aunque el puntero salga de su rect. Es la base genérica de arrastres: divisores, sliders, selección de texto, scrollbars y controles personalizados.

### API

En `Control`:

```cpp
void capture_mouse();
void release_mouse();
bool has_mouse_capture() const;
static Control* get_mouse_capture();
```

### Comportamiento

- Solo un control puede tener la captura a la vez.
- `capture_mouse()` reemplaza al capturador anterior.
- Mientras dure la captura, los eventos `MOUSE_BUTTON`, `MOUSE_MOTION` y `MOUSE_WHEEL` se ofrecen primero al control capturador, aunque el puntero esté fuera de su rect.
- Si el control capturador consume el evento, no se enruta al resto del árbol.
- Si no lo consume, el evento continúa por el recorrido normal.
- La captura no afecta a eventos de teclado.
- Se libera automáticamente si el control se destruye, se oculta o cambia la escena.
- `Control::can_receive_input()` debe devolver `true` para eventos de ratón mientras el control tenga captura.

### Integración con el frame

En `SceneManager`, antes de `root->route_input(events)`:

1. Resolver el control capturador por id.
2. Ofrecerle los eventos de ratón.
3. Eliminar los consumidos.
4. Entregar el resto al recorrido normal del árbol.

### Implementación

- Registro interno por `instance_id`, similar a `FocusManager`.
- Comprobación de que el id siga vivo antes de usarlo.
- `Control` expone la operación; la autoridad vive en un singleton interno de Core.

### Pruebas

- Captura recibe movimiento fuera de su rect.
- Evento consumido no llega a otro control.
- Evento no consumido sigue el recorrido normal.
- Destrucción del capturador lo libera sin puntero colgante.
- Cambio de escena limpia la captura.
- Ocultar el control libera la captura.

---

## CORE-04 — Ancho real de texto

**Complejidad:** L  
**Dependencias:** ninguna

### Motivación

El motor asume actualmente que cada codepoint ocupa una celda. Eso es incorrecto para caracteres CJK, emojis y algunos símbolos. El layout, el wrapping, los cursores y el recorte deben trabajar con columnas de terminal, no con cantidad de codepoints.

### API

Nuevo `Core/TextWidth.hpp`:

```cpp
namespace guayaba::TextWidth {

int codepoint_width(char32_t codepoint);   // 0, 1 o 2
int string_width(const std::string& text);
bool is_wide(char32_t codepoint);

}
```

### Comportamiento

- Caracteres de ancho 1: mayoría de letras, dígitos y puntuación.
- Ancho 2: caracteres East Asian Wide/Fullwidth y emojis con presentación ancha.
- Ancho 0: marcas combinantes y caracteres de control no imprimibles.
- Un codepoint desconocido se considera ancho 1.
- `\n` no forma parte de una línea; `wrap()` ya lo trata como separador.
- El renderer escribe un carácter ancho en su celda inicial y deja la celda de continuación marcada como ocupada.
- Si un carácter ancho no cabe en el espacio restante, no se dibuja y se rellena la celda con espacio.
- Las marcas de ancho 0 no se componen visualmente en esta versión; se omiten al dibujar. La API de medición sí las cuenta como 0.

### Integración

Debe actualizarse:

- `TextWrap::wrap()` y `TextWrap::measure_text()`.
- `ConsoleRenderer::put_text()` y el avance de columnas.
- `Label`, `Button` y `LineEdit` para recorte y posicionamiento.
- `ListView` para truncado de filas.
- `ListView` y `Table` para alineación por columnas.
- Movimiento del caret y scroll horizontal de `LineEdit`.
- `Table` y `Chart` para cualquier truncado o eje.

### Implementación

- Tabla de rangos de ancho generada o mantenida en el propio motor, sin dependencias externas.
- Resolver el ancho por codepoint, no por byte.
- Evitar consultas por celda en rutas calientes; cachear o precalcular por línea cuando sea posible.

### Pruebas

- Medición de texto ASCII, español, CJK y emojis.
- Wrapping con caracteres anchos.
- Recorte en el borde derecho.
- Caret y scroll horizontal en `LineEdit`.
- Dibujo sin desbordar el clip.
- `measure_text()` coincide con el ancho visual.

---

## CORE-05 — Capa de overlays

**Complejidad:** L  
**Dependencias:** CORE-01, CORE-03

### Motivación

Los popups, menús desplegables, diálogos y tooltips necesitan dibujarse por encima de la escena y recibir entrada antes que ella. Sin una capa común, cada control inventaría su propia solución y el clipping del árbol rompería los popups.

### API

En `SceneManager`:

```cpp
struct OverlayOptions {
    bool modal = true;
    bool close_on_escape = false;
    bool close_on_outside_click = false;
};

NodeRef<Node> push_overlay(std::unique_ptr<Node> overlay,
                           OverlayOptions options = {});
bool pop_overlay();
void clear_overlays();
std::size_t overlay_count() const;
```

### Comportamiento

- Los overlays forman una pila.
- Se layoutan contra el rectángulo completo de la pantalla.
- Se dibujan después de la escena y de los overlays anteriores.
- La entrada se enruta primero al overlay superior.
- Un overlay modal impide que la entrada restante llegue a la escena.
- Un overlay no modal ofrece primero la entrada a sí mismo y luego deja el resto a la escena.
- `close_on_escape` cierra el overlay al recibir Escape sin consumir.
- `close_on_outside_click` cierra al hacer clic fuera de su rect.
- Al abrir un overlay modal se guarda el foco actual; al cerrarlo se intenta restaurar si el control sigue vivo.
- Cambiar de escena limpia todos los overlays.

### Implementación

- Pila interna de `std::unique_ptr<Node>` en `SceneManager`.
- Layout de la escena y luego de los overlays, o layout independiente por overlay contra la pantalla completa.
- Enrutado de entrada en orden inverso a la pila.
- El cierre debe pasar por la cola de borrado diferido si se produce durante un frame.

### Pruebas

- Un overlay se dibuja sobre la escena.
- Un modal bloquea la entrada de la escena.
- Escape y clic exterior cierran según opciones.
- La pila respeta el orden.
- Cambio de escena limpia overlays.
- El foco se restaura si el control original sigue vivo.

---

# 5. Nodos

## NODE-01 — `Table`

**Complejidad:** L  
**Dependencias:** CORE-04

### Motivación

`ListView` muestra filas de texto, pero no expone columnas, cabeceras, alineación ni selección de fila con estructura tabular. Una tabla genérica es uno de los controles de datos más reutilizables.

### API

```cpp
struct TableColumn {
    std::string title;
    int min_width = 0;
    int weight = 0;                 // 0 = ancho fijo; >0 = reparte espacio sobrante
    TextAlign align = TextAlign::Left;
};

class Table : public Control {
public:
    void set_columns(std::vector<TableColumn> columns);
    void set_rows(std::vector<std::vector<std::string>> rows);
    void set_cell_text(std::size_t row, std::size_t column, std::string text);

    void set_show_header(bool show);
    bool get_show_header() const;

    void set_column_separation(int cells);
    int get_column_separation() const;

    int selected_row() const;       // -1 = ninguna
    void set_selected_row(int row);
    void move_selection(int delta);

    int scroll() const;
    void set_scroll(int offset);

    void set_row_color(int row, uint16_t color);
    void clear_row_colors();

    void set_text_color(uint16_t color);
    void set_selection_background_color(uint16_t color);
    void set_selection_text_color(uint16_t color);
    void set_header_background_color(uint16_t color);
    void set_header_text_color(uint16_t color);

    StyleBox& get_stylebox();

    // Señales
    // selection_changed(int)
    // row_activated(int)
};
```

### Layout

- El área útil es el rect del control menos borde y márgenes del `StyleBox`.
- La cabecera ocupa una fila si está habilitada.
- Las filas de datos ocupan una fila cada una.
- Solo se dibujan las filas visibles según el scroll.
- Ancho de columnas:
  1. Empezar por `min_width`, o por el ancho del título si es mayor.
  2. Repartir el espacio restante entre columnas con `weight > 0`, proporcionalmente.
  3. Si no hay columnas con peso, el espacio sobrante queda a la derecha.
  4. Si la suma de mínimos excede el ancho, se recorta el contenido por la derecha.
- Sin scroll horizontal en esta versión.
- El texto se trunca con `...` cuando no cabe.
- La alineación se aplica dentro de cada celda.

### Entrada

- `FocusMode::CLICK`.
- Clic izquierdo sobre una fila la selecciona y toma foco.
- Rueda desplaza si hay overflow.
- Flechas Arriba/Abajo mueven la selección.
- Home/End van a la primera/última fila.
- PageUp/PageDown avanzan una página visible menos una fila.
- Enter sobre una fila emite `row_activated`.
- Clic sobre la misma fila seleccionada puede emitir `row_activated` si se define como doble clic; en esta versión se usa Enter para activar.

### Dibujo

- Cabecera con color de fondo y texto propios.
- Fila seleccionada con banda de selección.
- Filas con color opcional por fila.
- Ancho completo de la fila pintado para que la banda de selección no quede cortada.

### Tamaño mínimo

- Ancho: suma de mínimos de columnas + separaciones + marco.
- Alto: cabecera + al menos una fila + marco.
- `set_custom_minimum_size()` sigue mandando como suelo.

### Pruebas

- Reparto de anchos con y sin pesos.
- Truncado con texto ASCII y ancho.
- Selección, scroll y clamp.
- Home/End/PageUp/PageDown.
- Clic y rueda.
- Señales de selección y activación.
- Smoke test de dibujo.

---

## NODE-02 — `ProgressBar`

**Complejidad:** S  
**Dependencias:** ninguna

### API

```cpp
class ProgressBar : public Control {
public:
    void set_range(double min, double max);
    double get_min() const;
    double get_max() const;

    void set_value(double value);
    double get_value() const;

    void set_indeterminate(bool indeterminate);
    bool is_indeterminate() const;

    void set_show_percentage(bool show);
    void set_text(std::string text);

    void set_fill_color(uint16_t color);
    void set_background_color(uint16_t color);
    void set_text_color(uint16_t color);

    StyleBox& get_stylebox();

    // Señal: value_changed(double)
};
```

### Comportamiento

- `value` se acota a `[min, max]`.
- Si `max <= min`, el rango se considera degenerado y la barra se dibuja vacía.
- La barra llena `floor(ancho * ratio)` celdas del content rect.
- Si `show_percentage`, dibuja el porcentaje centrado.
- Si hay `text`, sustituye al porcentaje.
- Modo indeterminado: un bloque de ancho fijo se desplaza de izquierda a derecha en bucle.
- `set_indeterminate(false)` restaura el dibujo por valor.
- La señal `value_changed` solo se emite cuando el valor efectivo cambia.

### Tamaño mínimo

- `{10, 1}` por defecto, más el marco del `StyleBox`.
- El texto puede ampliar el mínimo si se desea, pero no es obligatorio.

### Pruebas

- Clamp de valor.
- Rango degenerado.
- Cálculo de celdas para varios anchos y ratios.
- Emisión de señal solo al cambiar.
- Animación indeterminada avanza con `delta_time`.

---

## NODE-03 — `Spinner`

**Complejidad:** S  
**Dependencias:** ninguna

### API

```cpp
class Spinner : public Control {
public:
    void set_frames(std::vector<std::string> frames);
    const std::vector<std::string>& get_frames() const;

    void set_interval(double seconds);
    double get_interval() const;

    void start();
    void stop();
    void set_running(bool running);
    bool is_running() const;

    void set_text_color(uint16_t color);
    void set_background_color(uint16_t color);
};
```

### Comportamiento

- Frames por defecto: `{"|", "/", "-", "\\"}`.
- `update(delta_time)` avanza el frame cuando se acumula `interval`.
- Si no está corriendo, dibuja el frame actual sin avanzar.
- Si `frames` está vacío, no dibuja nada.
- El frame actual se dibuja en la esquina superior izquierda del content rect.
- `interval <= 0` se trata como el intervalo por defecto.

### Tamaño mínimo

- `{1, 1}` más el marco.

### Pruebas

- Avance de frames con delta.
- Stop/start.
- Lista vacía.
- Intervalo inválido.

---

## NODE-04 — `Chart` multi-serie

**Complejidad:** L  
**Dependencias:** CORE-04

### Motivación

`Graph` representa una sola serie y no tiene ejes ni leyenda. Se necesita un gráfico genérico para comparar varias series de datos.

### API

```cpp
struct ChartSeries {
    std::string name;
    std::vector<double> values;   // del más antiguo al más reciente
    uint16_t color = 7;
};

class Chart : public Control {
public:
    void set_series(std::vector<ChartSeries> series);
    void add_series(ChartSeries series);
    void clear_series();
    const std::vector<ChartSeries>& get_series() const;

    void set_capacity(int samples);   // 0 = sin límite
    int get_capacity() const;

    void set_range(double min, double max);
    void clear_range();
    bool has_range() const;

    void set_show_axes(bool show);
    void set_show_legend(bool show);
    void set_y_tick_count(int ticks);

    void set_x_labels(std::vector<std::string> labels);
    void clear_x_labels();

    void set_background_color(uint16_t color);
    void set_axis_color(uint16_t color);
    void set_text_color(uint16_t color);
};
```

### Comportamiento

- Cada serie mantiene sus propios valores y color.
- El rango vertical es fijo si se configuró; si no, es el mínimo/máximo de las series visibles, ampliado si es degenerado.
- La ventana horizontal muestra las muestras más recientes cuando hay más que píxeles disponibles.
- Si hay menos muestras que columnas, las muestras se distribuyen sobre el ancho disponible.
- Los ejes son opcionales.
- La leyenda es opcional y ocupa filas en la parte inferior; los nombres largos se truncan.
- Las etiquetas X son opcionales y ocupan una fila inferior si están presentes.

### Dibujo

- Usar glifos Braille (`U+2800` a `U+28FF`) para resolución subcelular 2×4.
- Cada celda Braille contiene hasta 8 puntos; cada serie dibuja sus puntos en su color.
- Las series se dibujan en orden; si dos series comparten un punto, el color de la última gana.
- Conectar muestras consecutivas con una línea Bresenham en coordenadas de puntos Braille.
- Los ejes y etiquetas usan caracteres ASCII o de caja, de ancho 1.
- El área de plot excluye el gutter de etiquetas Y, la fila de etiquetas X y las filas de leyenda.
- Si el área de plot es demasiado pequeña, no dibujar datos pero sí el fondo.

### Tamaño mínimo

- `{12, 4}` más el marco.

### Pruebas

- Mapeo de valores a coordenadas Braille.
- Rango automático y fijo.
- Ventana de muestras.
- Leyenda y etiquetas.
- Series vacías.
- Smoke test de dibujo.

---

## NODE-05 — `CheckBox`

**Complejidad:** S  
**Dependencias:** ninguna

### API

```cpp
class CheckBox : public Control {
public:
    void set_text(std::string text);
    const std::string& get_text() const;

    void set_checked(bool checked);
    bool is_checked() const;
    void toggle();

    void set_glyphs(char32_t checked_mark, char32_t unchecked_mark);

    void set_text_color(uint16_t color);
    void set_background_color(uint16_t color);

    StyleBox& get_stylebox();

    // Señal: toggled(bool)
};
```

### Comportamiento

- Dibujo por defecto: `[x] texto` o `[ ] texto`.
- Los glifos son configurables; deben ser de ancho 1.
- Clic izquierdo dentro del control alterna el estado.
- Space y Enter alternan mientras tiene foco.
- `toggled(bool)` solo se emite cuando el estado cambia.
- Toma foco con clic; `FocusMode::CLICK`.

### Tamaño mínimo

- Ancho: 4 columnas del indicador + texto + marco.
- Alto: 1 fila + marco.

### Pruebas

- Toggle por clic y teclado.
- Señal solo al cambiar.
- Texto vacío.
- Glifos personalizados.
- Clamp del mínimo.

---

## NODE-06 — `SpinBox`

**Complejidad:** M  
**Dependencias:** ninguna

### API

```cpp
class SpinBox : public LineEdit {
public:
    void set_range(double min, double max);
    double get_min() const;
    double get_max() const;

    void set_step(double step);
    double get_step() const;

    void set_decimals(int decimals);
    int get_decimals() const;

    void set_value(double value);
    double get_value() const;

    void set_wrap(bool wrap);
    bool get_wrap() const;

    // Señal: value_changed(double)
};
```

### Comportamiento

- Hereda edición de texto, foco y dibujo de `LineEdit`.
- Reserva las dos columnas derechas del content rect para flechas arriba/abajo.
- El texto se formatea con `decimals` decimales.
- Al editar, si el texto es un número válido, actualiza el valor y emite `value_changed` cuando cambia.
- Flecha Arriba/Abajo incrementan/decrementan en `step` mientras tiene foco.
- PageUp/PageDown incrementan/decrementan en `10 * step`.
- Clic en la zona de flechas incrementa/decrementa.
- Enter y pérdida de foco reformatean y acotan el valor.
- `wrap` permite pasar del máximo al mínimo y viceversa.
- `step <= 0` se normaliza a un valor positivo mínimo.
- `max <= min` deja el control en modo lectura con el mínimo.

### Tamaño mínimo

- El mínimo de `LineEdit` más dos columnas.
- El `StyleBox` debe llevar margen derecho adicional de 2 celdas para que el texto no se dibuje debajo de las flechas.

### Pruebas

- Parseo y formateo.
- Clamp y wrap.
- Flechas y PageUp/PageDown.
- Clic en flechas.
- Señal solo al cambiar.
- Valores inválidos.
- Decimales negativos se normalizan a 0.

---

## NODE-07 — `OptionButton`

**Complejidad:** M  
**Dependencias:** CORE-05

### API

```cpp
class OptionButton : public Control {
public:
    void set_items(std::vector<std::string> items);
    const std::vector<std::string>& get_items() const;

    void set_selected(int index);
    int get_selected() const;
    std::string get_selected_text() const;

    void set_placeholder(std::string text);

    void set_text_color(uint16_t color);
    void set_background_color(uint16_t color);

    StyleBox& get_stylebox();

    // Señal: selection_changed(int)
};
```

### Comportamiento

- Muestra el texto seleccionado o el placeholder.
- Clic o Enter/Space abre un popup con la lista de opciones.
- El popup se crea mediante `SceneManager::push_overlay`.
- Arriba/Abajo mueven la opción resaltada; Enter selecciona; Escape cierra.
- Clic fuera cierra sin cambiar.
- Clic en una opción selecciona y cierra.
- El popup se posiciona debajo del control; si no cabe, encima.
- El ancho del popup es al menos el del control.
- `selection_changed` solo se emite si cambia el índice.
- `set_selected(-1)` deja sin selección.
- Índices fuera de rango se acotan; `-1` se conserva como sin selección.

### Tamaño mínimo

- Ancho del texto más ancho + indicador de despliegue + marco.
- Alto: 1 fila + marco.

### Pruebas

- Selección y clamp.
- Apertura/cierre del popup mediante overlay.
- Teclado y clic.
- Escape y clic fuera.
- Señal solo al cambiar.
- Lista vacía.

---

## NODE-08 — `GridContainer`

**Complejidad:** S  
**Dependencias:** ninguna

### API

```cpp
class GridContainer : public Container {
public:
    void set_columns(int columns);
    int get_columns() const;

    void set_h_separation(int cells);
    int get_h_separation() const;

    void set_v_separation(int cells);
    int get_v_separation() const;
};
```

### Comportamiento

- Coloca los hijos Control en orden fila por fila.
- `columns <= 0` se normaliza a 1.
- Ancho de cada columna: máximo mínimo de los hijos de esa columna.
- Alto de cada fila: máximo mínimo de los hijos de esa fila.
- Si el contenedor es más grande que la grilla, el bloque se coloca con `content_alignment`.
- Si hay hijos con `Grow::Both`, el espacio sobrante se reparte por igual entre las columnas y filas correspondientes, de forma análoga a `HBox`/`VBox`.
- Los hijos no Control no aportan mínimo, pero se posicionan igual que en otros contenedores.

### Tamaño mínimo

- Suma de anchos de columna + separaciones horizontales.
- Suma de altos de fila + separaciones verticales.
- Respetar `custom_minimum_size`.

### Pruebas

- 1, 2 y N columnas.
- Mínimos por columna/fila.
- Separaciones.
- Grow y alineación.
- Hijos no Control.

---

## NODE-09 — `MarginContainer`

**Complejidad:** S  
**Dependencias:** ninguna

### API

```cpp
class MarginContainer : public Container {
public:
    void set_margins(EdgeSize margins);
    void set_margins(int left, int top, int right, int bottom);
    EdgeSize get_margins() const;
};
```

### Comportamiento

- Aplica márgenes a su rect para obtener el rect de contenido.
- Los hijos se layoutan contra ese rect.
- El mínimo es el mínimo de los hijos más los márgenes.
- No dibuja nada.
- Márgenes negativos se normalizan a 0.

### Pruebas

- Layout con márgenes.
- Mínimo con y sin hijos.
- Márgenes negativos.
- Hijos no Control.

---

## NODE-10 — `TabContainer`

**Complejidad:** M  
**Dependencias:** CORE-01

### API

```cpp
class TabContainer : public Container {
public:
    void set_current_tab(int index);
    int get_current_tab() const;
    int get_tab_count() const;

    void set_tab_title(int index, std::string title);
    const std::string& get_tab_title(int index) const;

    void set_tab_bar_height(int rows);   // por defecto 1
    void set_tab_separation(int cells);

    // Señal: tab_changed(int)
};
```

### Comportamiento

- Cada hijo Control es una pestaña.
- Solo la pestaña activa es visible; el resto se oculta con CORE-01.
- La barra de pestañas muestra los títulos en orden.
- Clic sobre una pestaña la activa.
- Left/Right mueven la pestaña activa cuando el contenedor tiene foco; Home/End van a la primera/última.
- Si el título no cabe, se trunca con `...`.
- `tab_changed` se emite solo al cambiar de pestaña.
- Al añadir o quitar hijos, el índice actual se acota.
- Sin pestañas, no dibuja contenido.

### Layout

- El rect de contenido es el del contenedor menos la barra de pestañas.
- La pestaña activa se layouta contra ese rect con sus propios anchors.
- Las pestañas inactivas no se layoutan.

### Tamaño mínimo

- Ancho: máximo entre el mínimo de los hijos y el ancho de la barra de pestañas.
- Alto: altura de barra + mínimo del hijo activo más alto.

### Pruebas

- Activación por clic y teclado.
- Solo la pestaña activa se dibuja.
- Títulos truncados.
- Eliminar hijos y acotar índice.
- Señal al cambiar.

---

## NODE-11 — `SplitContainer`

**Complejidad:** M  
**Dependencias:** CORE-03

### API

```cpp
enum class SplitOrientation {
    VerticalDivider,     // dos paneles lado a lado
    HorizontalDivider,   // dos paneles arriba/abajo
};

class SplitContainer : public Container {
public:
    void set_orientation(SplitOrientation orientation);
    SplitOrientation get_orientation() const;

    void set_split_offset(int offset);
    int get_split_offset() const;

    void set_min_first(int cells);
    void set_min_second(int cells);

    void set_divider_width(int cells);
    int get_divider_width() const;

    // Señal: split_offset_changed(int)
};
```

### Comportamiento

- Espera exactamente dos hijos Control.
- `VerticalDivider` reparte el ancho; `HorizontalDivider`, el alto.
- El offset se acota para respetar los mínimos de ambos paneles y el ancho del divisor.
- El divisor es arrastrable con el ratón mediante captura.
- Con foco, Left/Right o Up/Down ajustan el offset según orientación.
- `split_offset_changed` se emite cuando el offset efectivo cambia.
- El divisor se dibuja con un carácter configurable o con `StyleBox`.

### Tamaño mínimo

- Suma de mínimos + ancho del divisor.

### Pruebas

- Layout en ambas orientaciones.
- Clamp de offset.
- Arrastre del divisor.
- Teclado.
- Señal solo al cambiar.
- Más o menos de dos hijos: comportamiento definido (ignorar extra o no dibujar).

---

## NODE-12 — `Timer`

**Complejidad:** S  
**Dependencias:** ninguna

### API

```cpp
class Timer : public Node {
public:
    void set_wait_time(double seconds);
    double get_wait_time() const;

    void set_one_shot(bool one_shot);
    bool is_one_shot() const;

    void set_autostart(bool autostart);
    bool get_autostart() const;

    void start();
    void start(double wait_time);
    void stop();
    bool is_stopped() const;
    double get_time_left() const;
    int get_ticks() const;

    // Señal: timeout()
};
```

### Comportamiento

- Acumula `delta_time` mientras está activo.
- Al alcanzar `wait_time`, emite `timeout`.
- En modo repetitivo, reinicia el contador y sigue.
- En modo one-shot, se detiene.
- `wait_time <= 0` se normaliza a un valor mínimo positivo, por ejemplo `0.001`.
- `autostart` hace que arranque en `on_enter_tree`.
- Si el nodo está oculto, no avanza (CORE-01).
- `get_ticks()` cuenta las emisiones de `timeout`.

### Pruebas

- Un disparo y repetitivo.
- Acumulación con deltas variables.
- Stop/start.
- Autostart.
- `wait_time` inválido.
- Nodo oculto no avanza.

---

# 6. Recursos

## RES-01 — `Theme`

**Complejidad:** L  
**Dependencias:** ninguna

### Motivación

Los controles configuran colores y `StyleBox` por separado. Un tema centralizado permite una apariencia coherente sin repetir configuración y sin recorrer el árbol manualmente.

### API

```cpp
class Theme {
public:
    static Theme& get_default();

    void set_style(const std::string& key, StyleBox style);
    void set_color(const std::string& key, uint16_t color);

    const StyleBox& style(const std::string& key, const StyleBox& fallback) const;
    uint16_t color(const std::string& key, uint16_t fallback) const;

    bool has_style(const std::string& key) const;
    bool has_color(const std::string& key) const;

    std::uint64_t revision() const;
};

void apply_theme(Node& root, const Theme& theme);
```

En `Control`:

```cpp
virtual void apply_theme(const Theme& theme);
```

### Claves canónicas iniciales

- `panel`
- `button.normal`, `button.hover`, `button.pressed`, `button.disabled`
- `line_edit`
- `list_view`
- `table`
- `progress_bar`
- `check_box`
- `spin_box`
- `option_button`
- `tab_container`
- `split_container`
- `text.primary`, `text.secondary`, `text.disabled`
- `selection.background`, `selection.text`

### Comportamiento

- `Theme::get_default()` devuelve una instancia global mutable.
- Cada control implementa `apply_theme()` para leer sus claves y actualizar sus estilos.
- `apply_theme(root, theme)` recorre el árbol y llama a `apply_theme()` en cada Control.
- Los valores por defecto deben reproducir la apariencia actual del motor.
- Cambiar el tema no debe alterar layout de forma inesperada; si un `StyleBox` cambia márgenes, el siguiente layout lo refleja.
- Los controles pueden seguir aceptando `set_stylebox()` manual, que tiene prioridad sobre el tema hasta el siguiente `apply_theme()`.

### Pruebas

- Aplicar un tema cambia colores y bordes.
- Claves ausentes usan el fallback.
- `apply_theme` recorre todo el árbol.
- Los defaults actuales no cambian.
- Cambiar márgenes del tema afecta al layout siguiente.

---

# 7. Renderer

## REN-01 — Renderizado diferencial

**Complejidad:** M  
**Dependencias:** CORE-04

### Motivación

`present()` envía actualmente una representación completa del buffer en cada frame. Para terminales grandes o frames frecuentes, enviar solo las celdas cambiadas reduce tráfico y parpadeo.

### API

```cpp
void ConsoleRenderer::set_diff_rendering(bool enabled);
bool ConsoleRenderer::is_diff_rendering() const;
void ConsoleRenderer::invalidate();
```

### Comportamiento

- El renderer mantiene una copia del último buffer presentado.
- En el primer frame, tras un resize o tras `invalidate()`, se presenta el frame completo.
- En frames posteriores, se calculan rangos contiguos de celdas cambiadas por fila.
- Cada rango se dibuja con posicionamiento de cursor y los atributos de color correspondientes.
- Las celdas de continuación de caracteres anchos se tratan como parte de la misma unidad.
- Si el buffer cambia de tamaño, se invalida el estado anterior.
- `set_diff_rendering(false)` restaura el comportamiento completo.
- La implementación no debe depender de una plataforma concreta.

### Pruebas

- Primer frame completo.
- Frame sin cambios no escribe celdas.
- Cambio de una celda genera un rango.
- Cambio de color sin cambio de carácter se detecta.
- Resize invalida.
- Caracteres anchos no se separan de su celda de continuación.

---

# 8. Requisitos transversales

## 8.1 Estructura de archivos

- Cabeceras públicas en `include/guayaba/...`.
- Implementaciones en `src/...`.
- Nuevos `.cpp` se recogen automáticamente por el `GLOB_RECURSE` existente.
- No incluir cabeceras de plataforma en `include/`.

## 8.2 Compatibilidad

- Los nuevos campos deben tener valores por defecto que preserven el comportamiento actual.
- No se permite romper la semántica de ownership, `NodeRef` o `ScriptRef`.
- Los nodos nuevos deben respetar `free()`/`queue_free()` y el orden de destrucción diferida.
- `Node::update`, `Node::draw`, `Node::update_layout` y `Node::route_input` deben seguir siendo llamados por las implementaciones derivadas cuando corresponda.

## 8.3 Pruebas

Cada adición debe incluir:

- Pruebas unitarias headless.
- Pruebas de layout con rects conocidos.
- Pruebas de entrada sintética cuando aplique.
- Smoke test de dibujo cuando aplique.
- Casos límite: vacío, cero, negativo, fuera de rango, tamaño pequeño.

## 8.4 Documentación

Cada nodo o adición debe documentarse en `README.md` con:

- Propósito.
- Ejemplo de uso.
- API principal.
- Semántica de layout, entrada y señales.
- Limitaciones conocidas.

## 8.5 Estilo

- Código y nombres de API en inglés.
- Comentarios de código en inglés, siguiendo el estilo existente.
- README y comentarios de CMake en español.
- Evitar dependencias externas y asignaciones dinámicas innecesarias en rutas de dibujo.

---

# 9. Adiciones diferidas

Estas adiciones son genéricas, pero no forman parte del alcance inicial. Se documentan para que el diseño futuro no las contradiga.

## DIF-01 — `Slider`

**Complejidad:** M  
**Dependencias:** CORE-03

Control de valor continuo con rango, paso, orientación horizontal/vertical, arrastre con captura de ratón, teclado y señal `value_changed(double)`.

## DIF-02 — `Dialog`

**Complejidad:** L  
**Dependencias:** CORE-05, NODE-01, NODE-02

Ventana modal con título, contenido, botones de acción y señal de resultado. Debe usar la capa de overlays, capturar foco y cerrarse con Escape si está configurado.

## DIF-03 — `Tooltip`

**Complejidad:** M  
**Dependencias:** CORE-05, NODE-12

Consejo flotante tras un retardo de hover. Debe usar overlays no modales y un `Timer` interno. El texto se posiciona junto al puntero sin salir de la pantalla.

## DIF-04 — `RichTextLabel`

**Complejidad:** L  
**Dependencias:** CORE-04

Texto con spans de color y estilo, wrapping por ancho de terminal y alineación. Requiere un modelo de runs o marcado simple y no debe romper `Label`.

## DIF-05 — Portapapeles

**Complejidad:** M  
**Dependencias:** ninguna

API genérica `Clipboard::get_text()` / `Clipboard::set_text()` para copiar y pegar en `LineEdit` y otros controles. La implementación Linux puede usar OSC 52 y la de Windows la API de consola; ambas quedan detrás de `src/Terminal/`.

## DIF-06 — Color extendido

**Complejidad:** L  
**Dependencias:** ninguna

Soporte opcional para colores ANSI de 256 y 24 bits. Requiere ampliar la representación de color de `TermChar` sin romper la API de 16 colores existente. Debe detectar capacidad o permitir configuración explícita.

---

# 10. Roadmap de implementación

## Fase 1 — Fundamentos y controles básicos

1. CORE-01 Visibilidad.
2. CORE-02 Llamadas diferidas.
3. CORE-03 Captura de ratón.
4. CORE-04 Ancho real de texto.
5. NODE-08 `GridContainer`.
6. NODE-09 `MarginContainer`.
7. NODE-02 `ProgressBar`.
8. NODE-03 `Spinner`.
9. NODE-05 `CheckBox`.
10. NODE-12 `Timer`.
11. NODE-01 `Table`.

## Fase 2 — Datos y composición

1. NODE-04 `Chart`.
2. NODE-06 `SpinBox`.
3. NODE-10 `TabContainer`.
4. NODE-11 `SplitContainer`.

## Fase 3 — Popups, tema y rendimiento

1. CORE-05 Overlays.
2. NODE-07 `OptionButton`.
3. RES-01 `Theme`.
4. REN-01 Renderizado diferencial.
5. Adiciones diferidas según necesidad real.

---

# 11. Criterios de aceptación global

Una adición se considera terminada cuando:

- Compila en Linux y Windows sin warnings nuevos relevantes.
- No añade dependencias externas.
- Tiene pruebas headless que pasan.
- Respeta el orden de frame y las reglas de ownership.
- No cambia el comportamiento por defecto del motor.
- Está documentada en `README.md`.
- No filtra cabeceras de plataforma a `include/`.
- Tiene un ejemplo de uso mínimo y verificable.

---

# 12. No objetivos

- Convertir Guayaba en un framework de aplicación.
- Añadir lógica de negocio, persistencia o networking.
- Gestionar procesos, recursos del sistema o métricas del sistema operativo.
- Introducir un sistema de temas complejo con herencia y cascada.
- Implementar un motor de layout CSS.
- Añadir dependencias gráficas o de terceros.
- Garantizar composición de graphemes complejos en esta versión.
