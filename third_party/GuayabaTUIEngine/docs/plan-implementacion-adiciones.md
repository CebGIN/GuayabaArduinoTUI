# Plan de implementación — adiciones genéricas a GuayabaTUIEngine

**Documento de trabajo.** Acompaña a
[`especificacion-adiciones-guayaba.md`](./especificacion-adiciones-guayaba.md).
No sustituye a la especificación: la traduce a cambios concretos sobre el
código que existe hoy.

**Estado del árbol en el momento de escribir el plan:** 55 archivos
modificados sin commitear (reescritura de comentarios) y `AGENTS.md`/`docs/`
sin seguimiento. El plan asume que ese trabajo se commitea o se aparta antes de
empezar; no se debe implementar encima de un árbol sucio.

**Revisión:** 3. La §0.2 recoge las decisiones cerradas en la entrevista y la
§0.3 las desviaciones conscientes respecto a la especificación.

**Estado de implementación:** completo para el alcance vigente. Las adiciones
entraron una por commit (F0.5, CORE-01, CORE-03, CORE-02, NODE-08, NODE-09,
NODE-02, NODE-03, NODE-05, NODE-12, NODE-06, NODE-11, RES-01), con la
documentación de cada fase en un commit aparte. Los 16 tests headless pasan,
también con `-DGUAYABA_SANITIZE=ON`. Lo marcado como **APLAZADO** sigue fuera de
esta revisión.

---

## 0. Alcance vigente (revisión 3, tras la entrevista)

### 0.1 Qué se implementa y qué se aplaza

**Activo:**

| Fase | Adiciones |
|---|---|
| Fase 0.5 | `SceneManager::run_frame()` + `tests/frame_order.cpp` |
| Fase 1 | CORE-01, CORE-03, CORE-02, NODE-08, NODE-09, NODE-02, NODE-03, NODE-05, NODE-12 |
| Fase 2 | NODE-06, NODE-11 |
| Fase 3 | RES-01 |

**Aplazado:**

| Aplazado | Motivo |
|---|---|
| **CORE-04 — Ancho real de texto** | Decisión de producto |
| **REN-01 — Renderizado diferencial** | Decisión de producto (depende de CORE-04) |
| **CORE-05 — Capa de overlays** | Aplazado por alcance; CORE-01 y CORE-03 ya estarán disponibles |
| **NODE-10 — `TabContainer`** | Aplazado por alcance; CORE-01 ya estará disponible |
| **NODE-01 — `Table`** | Depende de CORE-04 |
| **NODE-04 — `Chart`** | Depende de CORE-04 |
| **NODE-07 — `OptionButton`** | Depende de CORE-05 |

CORE-01 se adelanta y se completa: la visibilidad funcional entra en la Fase
1, con mínimos y recorrido de foco incluidos. CORE-05 y NODE-10 siguen
aplazados por decisión de alcance, no porque les falte dependencia.

Las secciones de lo aplazado se conservan marcadas con **APLAZADO**, para
retomarlas sin rediseñar.

### 0.2 Decisiones cerradas en la entrevista

**Proceso**

| Tema | Decisión |
|---|---|
| Commits | Uno por adición, con código y tests |
| Documentación | README al cerrar cada fase, no en cada commit |
| Tests | Agrupados: `basic_controls.cpp` (ProgressBar, Spinner, CheckBox, Timer) y `containers.cpp` (GridContainer, MarginContainer); propios: `frame_order`, `visibility`, `mouse_capture`, `deferred_calls`, `spinbox`, `split_container`, `theme` |
| CMake | Bloques `add_executable` explícitos, sin helper |
| Warnings | `-Wall -Wextra` solo en tests, sin `-Werror` |
| Sanitizers | Opción `GUAYABA_SANITIZE` en librería y tests |
| Nombres API | `get_`/`set_`/`is_`; excepciones donde ya existe un sustantivo (`ListView::selected()`, `scroll()`) |

**Frame y visibilidad**

| Tema | Decisión |
|---|---|
| Seam de frame | `SceneManager::run_frame(ConsoleRenderer&, std::vector<InputEvent>)` público; eventos inyectados; incluye `clear_buffer`, present y `frame_count`. El `resize` contra el terminal lo hace `start_running()` antes de llamar |
| Visibilidad | Wrapper no virtual + hooks `on_update`, `on_update_layout`, `on_route_input`, `on_route_unhandled_input`, `on_draw` |
| Compatibilidad | Se rompen los overrides externos de `update/draw/...`; se documenta la migración |
| `is_visible_in_tree()` | Recorre ancestros; sin caché en la primera versión |
| Foco al ocultar | Dirigido: solo se libera si el foco está dentro del subárbol |
| Mínimos | Los hijos ocultos no aportan al mínimo |
| Foco navegable | Los controles ocultos no entran en `get_focusable()` |

**Core**

| Tema | Decisión |
|---|---|
| Captura | Autoridad en `detail::MouseCapture` (singleton por id) |
| Despacho | `Control::route_captured_input(std::vector<InputEvent>&)` estático público |
| Borrado de consumidos | In-place, como `Control::on_route_input` |
| Precondición de captura | `capture_mouse()` exige `is_visible_in_tree()` |
| Drenado diferido | Privado; se prueba a través de `run_frame()` |
| Excepción diferida | Reencolar las restantes y relanzar |
| Llamada vacía | `call_deferred({})` se ignora |

**Controles**

| Tema | Decisión |
|---|---|
| Grid: growers | Solo las columnas/filas con algún `Grow::Both` absorben sobrante |
| Grid: resto | A la primera columna/fila con grower |
| Grid: hijos no Control | Bloque completo, como `Container` |
| Margin: mínimo | Máximo de los hijos + márgenes |
| ProgressBar: indeterminado | Fase por tiempo acumulado; bloque del 25%, mínimo 1 |
| Spinner | Intervalo 0.1 s; avance `floor(acumulado / intervalo)` |
| CheckBox | `[x]` de 3 columnas + espacio solo si hay texto |
| Timer: start | Reinicia tiempo, no ticks |
| Timer: `get_time_left()` | Restante congelado cuando está parado |
| SpinBox: parseo | `std::ostringstream` + `std::strtod` con locale clásico |
| SpinBox: edición | Valor en vivo + reformateo al confirmar (Enter/foco) |
| Split: ratio | `float` 0..1 sobre el espacio libre; señal `split_ratio_changed(float)` |
| Split: teclado | Una celda por pulsación (ratio = 1 / espacio libre) |
| Split: divisor | Solo `StyleBox`; por defecto vacío (invisible pero arrastrable) |

**Tema y errores**

| Tema | Decisión |
|---|---|
| Theme: aplicación | Solo `apply_theme(root, theme)` explícito |
| Theme: reparto | Virtual `apply_theme` por control |
| Theme: consultas | `get_style()` / `get_color()` por referencia, con fallback |
| Errores | Mixto: clamp/no-op para datos; `throw` para configuración inválida |

### 0.3 Desviaciones conscientes de la especificación

Estas decisiones se separan del texto original y deben quedar documentadas:

1. `SplitContainer` usa `split_ratio` (`float` 0..1) en vez de
   `split_offset` (celdas).
2. El divisor de `SplitContainer` se dibuja solo con `StyleBox`; no hay
   glyph configurable. Por defecto el `StyleBox` está vacío.
3. `CheckBox` usa `[x]` de 3 columnas + espacio condicional, no 4 fijas.
4. `Theme` expone `get_style()`/`get_color()` en vez de `style()`/`color()`.
5. `Node::update/update_layout/route_input/route_unhandled_input/draw` pasan
   a ser wrappers no virtuales; los hooks son `on_*`.
6. Los tests se agrupan por familias, no uno por adición.
7. La documentación se escribe al cerrar cada fase, no en el commit de cada
   adición.

### 0.4 Hooks para lo aplazado

- **CORE-04 / REN-01:** no se toca `TermChar`, no se añade `TextWidth`, no se
  añade `IOSTerminal::present_spans` y no se introduce truncado por columnas.
  Todo el texto sigue midiéndose por codepoints.
- **CORE-05:** `run_frame()` deja el punto de inserción de overlays entre el
  despacho de captura y la escena, y entre el draw de la escena y el present.
  No se implementa la pila.
- **NODE-10:** la visibilidad completa ya permite ocultar pestañas inactivas;
  el control no se implementa en esta revisión.
- **RES-01:** las claves de `Table`, `TabContainer` y `OptionButton` quedan
  como `TODO` documentado hasta que existan esos controles.
- **NODE-07:** depende de CORE-05; no se deja código a medias.

---

## 1. Diagnóstico del código actual

Lo que ya existe y se puede reutilizar:

| Pieza | Dónde | Qué aporta |
|---|---|---|
| `Node` | `include/guayaba/Nodes/Node.hpp`, `src/Nodes/Node.cpp` | Árbol, ownership, `NodeRef`, señales, `update/layout/route/draw` |
| `Control` | `include/guayaba/Nodes/UI/Control.hpp`, `src/Nodes/UI/Control.cpp` | Anchors, `Grow`, `cached_rect`, foco, `can_receive_input`, `on_gui_input` |
| `Container`/`HBox`/`VBox`/`PanelContainer` | `include/guayaba/Nodes/UI/` | Reparto de celdas, mínimos, `ContentAlignment`, `Grow::Both` |
| `FocusManager` | `include/guayaba/Core/Focus.hpp`, `src/Core/Focus.cpp` | Foco por id, recorrido de focusables, Tab |
| `DeletionQueue` | `src/Core/DeletionQueue.hpp` | Borrado diferido por id y por `unique_ptr` ya desparentado |
| `NodeRegistry` | `include/guayaba/Core/NodeRegistry.hpp` | Ids con generación; resolución segura |
| `TextWrap`/`Utf8` | `include/guayaba/Core/`, `src/Core/TextWrap.cpp` | Wrapping y medición **por codepoint**, no por byte |
| `ConsoleRenderer` | `include/guayaba/Renderer/ConsoleRenderer.hpp`, `.cpp` | Back buffer, clipping por primitiva, `put_text/put_char/fill_rect/draw_box` |
| `StyleBox` | `include/guayaba/Resources/Stylebox.hpp` | Fondo, borde, radio, márgenes de contenido |
| `ListView` | `include/guayaba/Nodes/UI/ListView.*` | Patrón exacto para `Table`: selección, scroll, señales, dibujo por fila |
| `LineEdit` | `include/guayaba/Nodes/UI/LineEdit.*` | Patrón exacto para `SpinBox`: caret, edición, señales |
| `ScrollView` | `include/guayaba/Nodes/UI/ScrollView.*` | Único arrastre existente; hoy usa polling y `can_receive_input`, no captura |
| Tests | `tests/*.cpp` | `assert()`, sin terminal, `CapturingTerminal` en `text_rendering.cpp` |

Lo que falta y condiciona el diseño:

1. **No hay visibilidad.** `Node` siempre se actualiza, se layouta, recibe
   entrada y se dibuja.
2. **No hay captura de ratón genérica.** `ScrollView` la simula con
   `dragging` + `can_receive_input`; no sirve para arrastrar fuera del rect.
3. **No hay cola de llamadas diferidas** ni ningún mutex en `SceneManager`.
4. **El ancho es “1 codepoint = 1 celda”.** `text_width()` en `Utf8.hpp`
   cuenta codepoints; `put_text()` avanza una columna por codepoint.
5. **`present()` envía siempre el buffer completo.**
6. **El bucle de frame no es testeable en headless.** `start_running()` abre
   terminal y contiene todo el orden del frame; `process_scene()` solo hace
   `update()`. Sin un seam, CORE-02 y CORE-03 no se pueden probar con
   `assert()` (ni, cuando se retomen, CORE-05 y REN-01).
7. **`TermChar::character` es `wchar_t`** (16 bits en Windows). Un emoji fuera
   del BMP no se puede representar en Windows con el tipo actual.

**En la revisión 3 se aplazan los puntos 4, 5 y 7** (ancho real, diff y
`TermChar`). El punto 1 (visibilidad) se implementa; los puntos 2, 3 y 6
siguen vigentes. Ver §0.

---

## 2. Prerrequisitos (Fase 0)

1. Commitear o apartar los 55 archivos modificados. Crear una rama de trabajo.
2. Verificar la línea base:

   ```bash
   cmake -S . -B build-tests -DGUAYABA_BUILD_TESTS=ON
   cmake --build build-tests
   ./build-tests/layout_alignment
   ./build-tests/key_parsing
   ./build-tests/input_routing
   ./build-tests/line_edit
   ./build-tests/graph
   ./build-tests/listview
   ./build-tests/text_rendering
   ```

   Sin `CMAKE_BUILD_TYPE` (los tests usan `assert()`; en Release con `NDEBUG`
   pasan en vacío).
3. No tocar `AGENTS.md` (debe quedar sin seguimiento).
4. Build opcional con sanitizers:

   ```bash
   cmake -S . -B build-asan -DGUAYABA_BUILD_TESTS=ON -DGUAYABA_SANITIZE=ON
   cmake --build build-asan
   ```

   La opción instrumenta librería y tests. `-Wall -Wextra` se aplica solo a
   los tests, sin `-Werror`.

---

## 3. Decisiones arquitectónicas transversales

Estas decisiones afectan a varias adiciones. Se toman **antes** de implementar
y se documentan en el README.

**Vigencia en la revisión 3:** D1, D2, D3 y D7 están activas. D4, D5, D6 y D8
quedan aplazadas junto con CORE-04, CORE-05, NODE-01, NODE-04, NODE-07,
NODE-10 y REN-01.

### D1 — Dónde se aplica la visibilidad: wrapper no virtual

`update`, `update_layout`, `route_input`, `route_unhandled_input` y `draw` son
virtuales y muchos nodos las sobrescriben. Poner el `return` solo en
`Node::*` no basta: `Label::draw`, `Button::draw`, `ListView::draw`,
`ScrollView::draw`, etc. dibujan antes de llamar a la base.

**Decisión:** convertir las cinco fases en wrappers no virtuales que
comprueban la visibilidad y delegan en hooks virtuales:

```cpp
// Node.hpp
void update(double dt);                    // no virtual
void update_layout(const Rect& parent);    // no virtual
void route_input(std::vector<InputEvent>&);// no virtual
void route_unhandled_input(const InputEvent&); // no virtual
void draw(ConsoleRenderer&, const Rect&);  // no virtual

protected:
virtual void on_update(double dt);
virtual void on_update_layout(const Rect& parent);
virtual void on_route_input(std::vector<InputEvent>&);
virtual void on_route_unhandled_input(const InputEvent&);
virtual void on_draw(ConsoleRenderer&, const Rect&);
```

Cada wrapper hace:

```cpp
void Node::update(double dt) {
    if (!is_active_in_tree()) return;
    on_update(dt);
}
```

- `is_active_in_tree()` es `visible && todos los ancestros visibles`;
  `is_visible_in_tree()` es la versión pública.
- Los bucles internos siguen llamando a los **wrappers**
  (`child->update(dt)`, `children[i]->route_input(events)`), así cada hijo se
  comprueba.
- Todos los `override` actuales se renombran a `on_*`: `Button::update` →
  `Button::on_update`, `Label::draw` → `Label::on_draw`, etc. Las llamadas a
  la base pasan a `Node::on_update`, `Control::on_draw`, etc.
- `enter_tree`/`exit_tree` siguen virtuales y no cambian de significado.
- `invalidate_cache_recursively` sigue virtual: no es una fase del frame.

**Compatibilidad:** esto rompe a cualquier subclase externa que hoy
sobrescriba `update/draw/...`. Se documenta en README con una nota de
migración. Es una excepción consciente a la regla de cambios aditivos.

**Coste:** `is_active_in_tree()` recorre la cadena de padres. La profundidad es
pequeña; si se mide en el futuro, se puede cachear con invalidación recursiva
en `set_visible`/`add_child`/`remove_child`. No se cachea en la primera versión.

**Foco y mínimos:** al ocultar, se libera el foco solo si el control enfocado
está dentro del subárbol; los hijos ocultos no aportan al mínimo ni entran en
`FocusManager::get_focusable()`.

### D2 — Un seam de frame testeable

**Decisión:** extraer el cuerpo del bucle de `start_running()` a un método
público nuevo:

```cpp
// Ejecuta exactamente un frame, con los eventos ya drenados.
// start_running() lo llama después de Input::refresh_input().
void run_frame(ConsoleRenderer& renderer, std::vector<InputEvent> events = {});
```

`run_frame()` contiene, en este orden exacto:

1. aplicar `next_scene` (con `FocusManager::clear()`, `MouseCapture::clear()`
   y `exit_tree/enter_tree`; cuando exista CORE-05, `clear_overlays()`);
2. `renderer.clear_buffer()`;
3. `drain_deferred_calls()`;
4. `root->update_layout(...)`;
5. `Control::route_captured_input(events)`;
6. `root->route_input(events)`; cuando exista CORE-05, los overlays se
   ofrecen antes y un modal corta el paso a la escena;
7. `route_unhandled_input` + bus;
8. `process_scene()`;
9. `root->draw(...)`; cuando exista CORE-05, los overlays se dibujan después;
10. `detail::drain_pending_deletions()`;
11. `renderer.present()` + `increase_frame_count()`.

`start_running()` conserva el `TerminalRestoreGuard`, el `refresh_input()`, el
`drain_input_events()`, el `resize` y el sleep de `target_fps`; solo delega el
cuerpo.

Si tras aplicar `next_scene` no hay escena, `run_frame()` no hace nada: ni
layout, ni present, ni `frame_count`. Es el mismo comportamiento que el bucle
actual.

**Por qué:** permite probar CORE-02 (orden de drenado), CORE-03 (captura antes
del árbol), CORE-05 (modalidad, cierre, foco) y REN-01 (frames sucesivos) sin
abrir un terminal. Es la inversión que más reduce el coste de pruebas del
resto del plan.

**Riesgo:** es un refactor del camino caliente. Mitigación: no cambiar el
orden ni una línea de semántica; ejecutar los 7 tests existentes antes y
después; añadir `tests/frame_order.cpp` con scripts que registren el orden.

### D3 — Captura de ratón: autoridad y punto de despacho

**Decisión:**

- Autoridad en `src/Core/MouseCapture.hpp/.cpp` (interno): singleton con
  `uint64_t captured_id_`, resolución por `NodeRegistry`, liberación perezosa
  si el id ya no resuelve.
- `Control` expone la API pública de la especificación y, además, un seam
  estático para el frame y los tests:

  ```cpp
  static void route_captured_input(std::vector<InputEvent>& events);
  ```

  Ofrece los eventos `MOUSE_BUTTON`, `MOUSE_MOTION` y `MOUSE_WHEEL` al
  capturador, borra in-place los consumidos y deja el resto.
  `SceneManager::run_frame` lo llama una sola vez antes de overlays/escena;
  los tests lo llaman antes de `root->route_input()`, replicando el contrato.
- `capture_mouse()` exige `is_visible_in_tree()`; un control oculto no captura.
- `Control::can_receive_input` devuelve `true` para ratón mientras
  `has_mouse_capture()`.
- `Node::set_visible(false)` libera la captura si el capturador está en el
  subárbol; `SceneManager` la limpia al cambiar de escena.
- No se refactoriza `ScrollView` en la Fase 1. Su arrastre actual sigue
  funcionando; migrarlo a `capture_mouse()` es una tarea aparte (ver §8).

**Alternativa descartada:** despachar dentro de `Node::route_input` cuando
`parent == nullptr`. Funciona en tests, pero con overlays hay varios “roots” y
el capturador recibiría el mismo evento no consumido más de una vez.

### D4 — Ancho real: `char32_t` en el renderer

La especificación pide emojis y CJK. En Linux `wchar_t` es de 32 bits; en
Windows es de 16 y no puede guardar un codepoint fuera del BMP.

**Decisión recomendada:** cambiar la representación de una celda a
`char32_t`:

```cpp
struct TermChar {
    char32_t character = U' ';
    uint16_t foreground = 7;
    uint16_t background = 0;
    bool continuation = false;   // segunda celda de un carácter ancho
};
```

y `ConsoleRenderer::put_char(..., char32_t character, ...)`. Los backends
codifican desde `char32_t`:

- Linux: UTF-8, sin cambios de fondo.
- Windows: BMP directo; fuera del BMP, par sustituto en dos celdas o `?`
  según lo que acepte `WriteConsoleOutputW`. Se documenta como limitación y se
  valida a mano.

**Si se quiere evitar el cambio de tipo**, la alternativa es mantener
`wchar_t` y documentar que los emojis no-BMP no se dibujan en Windows. La
medición (`TextWidth`) seguiría siendo correcta. Es una decisión de alcance:
el resto del plan no depende de ella, salvo `TermChar` y los dos backends.

`bool continuation` sí es necesario en cualquier caso: el renderer debe marcar
la segunda celda de un ancho 2 y `present()` debe saltársela para no desalinear
el cursor del terminal.

### D5 — Renderizado diferencial sin romper `IOSTerminal`

`IOSTerminal` solo tiene `present_buffer()`. Enviar rangos exige una operación
nueva. Para no romper a consumidores que implementan `IOSTerminal` (incluido
el `CapturingTerminal` de los tests), se añade un virtual **con
implementación por defecto**:

```cpp
struct CellSpan { int y; int x0; int x1; };  // x1 exclusivo

virtual void present_spans(const std::vector<TermChar>& buffer, Vec2 buffer_size,
                           const std::vector<CellSpan>& spans) {
    (void)spans;
    present_buffer(buffer, buffer_size);   // fallback: frame completo
}
```

Linux y Windows lo sobrescriben. `set_diff_rendering(true)` es opt-in: por
defecto el motor sigue enviando el frame completo.

### D6 — Overlays y borrado diferido

Los overlays son `unique_ptr` propiedad de `SceneManager`, es decir, raíces.
`Node::free()`/`queue_free()` lanzan si no hay padre. Por tanto:

- `pop_overlay()`/`clear_overlays()` llaman `exit_tree()`, mueven el
  `unique_ptr` a `detail::enqueue_detached_deletion()` y lo sacan de la pila.
- El objeto sigue vivo hasta el drenado de final de frame. Esto hace seguro
  cerrar un overlay desde su propio `on_gui_input`: el método sigue en la pila
  pero el objeto no se destruye.
- Nunca se destruye un overlay en línea durante el frame.

### D7 — `Theme` sin ciclos de inclusión

- `Theme.hpp` incluye `StyleBox.hpp` y declara `class Node;`.
- `Control.hpp` declara `class Theme;` y añade
  `virtual void apply_theme(const Theme& theme);` (definición por defecto
  vacía en `Control.cpp`).
- `apply_theme(Node&, const Theme&)` se declara en `Theme.hpp` y se define en
  `Theme.cpp`, donde `Node` está completo.
- Cada control concreto incluye `Theme.hpp` solo en su `.cpp`, no en su
  cabecera.

### D8 — Extraer `TextAlign`

`TableColumn` necesita `TextAlign`, que hoy vive en `Button.hpp`. Incluir
`Button.hpp` desde `Table.hpp` acopla dos controles sin motivo.

**Decisión:** mover el `enum class TextAlign` a
`include/guayaba/Nodes/UI/TextAlign.hpp`; `Button.hpp` y `Table.hpp` lo
incluyen. Es aditivo: quien incluya `Button.hpp` sigue viendo `TextAlign`.

---

## 4. Fase 1 — Fundamentos y controles básicos (alcance vigente)

Orden de ejecución recomendado (respeta dependencias y deja lo más simple
primero para fijar patrones):

1. F0.5 — `run_frame()` + `tests/frame_order.cpp` (D2).
2. CORE-01 — visibilidad + refactor a wrappers `on_*`.
3. CORE-03 — captura de ratón.
4. CORE-02 — llamadas diferidas.
5. NODE-08 — `GridContainer`.
6. NODE-09 — `MarginContainer`.
7. NODE-02 — `ProgressBar`.
8. NODE-03 — `Spinner`.
9. NODE-05 — `CheckBox`.
10. NODE-12 — `Timer`.

CORE-04 y NODE-01 quedan aplazados; sus secciones se conservan más abajo
marcadas como **APLAZADO**. Los contenedores de esta fase siguen midiendo
texto con `text_width()` por codepoints, que es el comportamiento actual.

> **Orden obligado:** CORE-01 va antes de CORE-03 porque la captura exige
> `is_visible_in_tree()`, y antes de los controles nuevos porque todos nacen
> ya con hooks `on_*`.

### F0.5 — Seam de frame

**Archivos:** `include/guayaba/Scene/SceneManager.hpp`,
`src/Scene/SceneManager.cpp`, `tests/frame_order.cpp`, `CMakeLists.txt`.

**Trabajo:**

- Declarar `run_frame(ConsoleRenderer&, std::vector<InputEvent>)`.
- Mover el cuerpo del `while` a `run_frame`, manteniendo el orden de §D2.
- `start_running()` queda: terminal, `Input::g_terminal`, bucle
  `while (is_running) { refresh_input(); renderer.resize(os_terminal->get_screen_size(renderer.get_buffer_size())); run_frame(renderer, drain_input_events()); sleep }`.
- El `resize` se queda en `start_running` porque `run_frame` no conoce el
  terminal; los tests construyen el renderer ya dimensionado.
- El sleep y `frame_start` se quedan en `start_running`.
- Test: un `Script<Node>` que apunta en un vector el orden
  `layout → input → process → draw`; comprobar que `run_frame` lo respeta y
  que un cambio de escena se aplica al principio del frame.

**Criterio de hecho:** los 7 tests existentes pasan sin cambios y el nuevo
test demuestra el orden.

### CORE-01 — Visibilidad de subárbol

**Archivos:**

- `include/guayaba/Nodes/Node.hpp`, `src/Nodes/Node.cpp`
- Renombrar los overrides a `on_*` en:
  `src/Nodes/UI/Control.cpp`, `Label.cpp`, `Button.cpp`, `ListView.cpp`,
  `LineEdit.cpp`, `Graph.cpp`, `ScrollView.cpp`, `PanelContainer.cpp`,
  `src/Nodes/NodeTextMatrix.cpp`
- `src/Nodes/UI/Container.cpp` (mínimos), `HBox.cpp`, `VBox.cpp`
- `src/Core/Focus.cpp`
- `src/Core/MouseCapture.cpp` (CORE-03)
- `tests/visibility.cpp`

**API:**

```cpp
void set_visible(bool visible);
bool is_visible() const;
bool is_visible_in_tree() const;

// Protegido: visible && todos los ancestros visibles.
bool is_active_in_tree() const;

// Para liberar el foco dirigido al ocultar.
bool is_ancestor_of(const Node* node) const;
```

`visible` privado, `true` por defecto. `is_visible_in_tree()` recorre
ancestros; no se cachea.

**Refactor de wrappers (D1):**

- `update`, `update_layout`, `route_input`, `route_unhandled_input` y `draw`
  pasan a ser no virtuales y comprueban `is_active_in_tree()`.
- Los hooks virtuales son `on_update`, `on_update_layout`, `on_route_input`,
  `on_route_unhandled_input` y `on_draw`.
- Todos los `override` actuales se renombran; las llamadas a la base pasan a
  `Node::on_*` / `Control::on_*`.
- Los bucles internos siguen llamando a los wrappers de los hijos, de modo
  que cada hijo se comprueba.
- `enter_tree`/`exit_tree` e `invalidate_cache_recursively` no cambian.

**Semántica fina:**

- `set_visible(false)`:
  - si el `Control` enfocado está en el subárbol, liberar **solo ese foco**
    (`FocusManager::get_focused()` + `is_ancestor_of`), no limpiar el foco
    global;
  - si el capturador está en el subárbol, liberar captura;
  - `invalidate_cache_recursively()` para que el rect viejo no se use.
- `set_visible(true)`: `invalidate_cache_recursively()`; el layout se
  recalcula en el siguiente frame.
- `on_enter_tree`/`on_exit_tree` no cambian: ocultar no saca del árbol.
- Las señales y el script se conservan.
- `Container::get_minimum_size()` y `HBox`/`VBox` ignoran hijos con
  `!child->is_visible()`.
- `FocusManager::collect_focusable` ignora `!control->is_visible_in_tree()`.
- Un nodo oculto no se actualiza, no se layouta, no recibe entrada y no se
  dibuja **aunque** se llame directamente a `root->draw()` o
  `root->route_input()`: los wrappers lo cortan.

**Pruebas (`tests/visibility.cpp`):**

- script `on_process` no corre en subárbol oculto;
- `draw` no escribe celdas (usar `CapturingTerminal` o un `Control` que cuente
  llamadas);
- ocultar un padre oculta descendientes;
- mostrar recalcula layout (rect cambia de un frame al siguiente);
- foco dirigido: se libera el foco dentro del subárbol, pero otro control
  conserva el suyo;
- captura se libera al ocultar;
- `get_focusable()` no incluye ocultos;
- mínimo de `HBox`/`VBox` no cuenta hijos ocultos;
- un control oculto no recibe `on_gui_input` ni `on_update`.

**Documentación:** sección “Visibilidad” en README, con la nota de migración
a `on_update`/`on_draw`/etc. y el matiz de que el rect queda obsoleto mientras
está oculto.

### CORE-03 — Captura de ratón

**Archivos:** `include/guayaba/Nodes/UI/Control.hpp`,
`src/Nodes/UI/Control.cpp`, `src/Core/MouseCapture.hpp/.cpp`,
`src/Scene/SceneManager.cpp`, `tests/mouse_capture.cpp`.

**API pública (Control):**

```cpp
void capture_mouse();
void release_mouse();
bool has_mouse_capture() const;
static Control* get_mouse_capture();
static void route_captured_input(std::vector<InputEvent>& events);  // seam D3
```

**Semántica fina:**

- `capture_mouse()` exige `is_visible_in_tree()`: si el control está oculto,
  no hace nada. Si es visible, reemplaza al capturador anterior.
- `release_mouse()` solo actúa si este control es el capturador.
- `get_mouse_capture()` resuelve el id; si el nodo murió, devuelve `nullptr` y
  limpia el id (sin puntero colgante).
- `can_receive_input`: para `MOUSE_*`, `true` si `has_mouse_capture()`.
- `route_captured_input`: recorre los eventos en orden y borra in-place los
  consumidos, como `Control::on_route_input`. Para cada evento de ratón llama
  `captor->handle_input(event)`; no toca teclas.
- `run_frame()` lo llama una vez, antes de overlays y escena.
- Al cambiar de escena, `SceneManager` limpia captura.
- Al ocultar el capturador o un ancestro, `Node::set_visible(false)` libera la
  captura (CORE-01).

**Pruebas:**

- movimiento fuera del rect llega al capturador;
- evento consumido no llega a otro control;
- evento no consumido sigue el recorrido normal;
- destruir el capturador deja `get_mouse_capture() == nullptr`;
- cambio de escena limpia;
- ocultar libera;
- un control oculto no puede capturar.

**Documentación:** sección “Captura de ratón”, con el patrón
`press → capture_mouse → motion → release_mouse`.

### CORE-02 — Llamadas diferidas seguras

**Archivos:** `include/guayaba/Scene/SceneManager.hpp`,
`src/Scene/SceneManager.cpp`, `tests/deferred_calls.cpp`.

**API:**

```cpp
using DeferredCall = std::function<void()>;
void call_deferred(DeferredCall call);

private:
// El frame lo llama en run_frame(). No es API pública; los tests lo ejercitan
// a través de run_frame().
void drain_deferred_calls();
```

**Miembros:** `std::mutex deferred_mutex; std::vector<DeferredCall> deferred_calls;`

**Semántica fina:**

- `call_deferred` bloquea y hace `push_back`. Cualquier hilo.
- Un `std::function` vacío se ignora (no se encola).
- `drain_deferred_calls`: si no hay escena, **no** drena (las llamadas
  esperan). Si hay escena, hace swap bajo mutex a una cola local y ejecuta en
  FIFO.
- `run_frame()` lo llama después de recibir los eventos y antes de
  `update_layout()`, para que los cambios afecten al layout del mismo frame.
- Las llamadas encoladas durante el drenado van a la cola real y se ejecutan
  en el frame siguiente (el swap lo garantiza).
- Excepción: se captura, se reencolan las llamadas restantes de la copia local
  (bajo mutex) y se relanza. La cola no queda bloqueada y no se pierden
  llamadas. El `TerminalRestoreGuard` existente sigue cubriendo el frame.
- No se limpian al cambiar de escena. Documentar `NodeRef`.

**Pruebas (a través de `run_frame`):**

- FIFO;
- encolar desde `std::thread` y comprobar que corre en el hilo del bucle
  (comparar `std::this_thread::get_id()`);
- una llamada que encola otra: la segunda corre al frame siguiente;
- excepción: la cola sigue usable y las restantes se ejecutan en el frame
  siguiente;
- sin escena no se ejecuta nada;
- una llamada vacía no se encola.

**Documentación:** sección “Llamadas diferidas”, con el ejemplo de un hilo
productor que captura `NodeRef` y no punteros.

### CORE-04 — Ancho real de texto

> **APLAZADO en la revisión 3.** No se implementa por ahora. El motor sigue
> midiendo y dibujando un codepoint por celda. NODE-01, NODE-04 y REN-01
> dependen de esta adición.

**Archivos nuevos:** `include/guayaba/Core/TextWidth.hpp`,
`src/Core/TextWidth.cpp`.

**Archivos a tocar:** `include/guayaba/Core/Utf8.hpp`,
`include/guayaba/Core/TermChar.hpp`,
`include/guayaba/Renderer/ConsoleRenderer.hpp`,
`src/Renderer/ConsoleRenderer.cpp`, `src/Terminal/LinuxTerminal.cpp`,
`src/Terminal/WindowsTerminal.cpp`,
`src/Nodes/UI/{Label,Button,LineEdit,ListView,Graph}.cpp`.

**API:**

```cpp
namespace guayaba::TextWidth {
int codepoint_width(char32_t codepoint);   // 0, 1 o 2
int string_width(const std::string& text);
bool is_wide(char32_t codepoint);
}
```

**Helpers adicionales recomendados** (necesarios para no duplicar lógica en
`LineEdit`, `ListView`, `Table` y `Chart`):

```cpp
// Byte offset del codepoint que empieza en la columna `column`.
std::size_t offset_for_column(const std::string& text, int column);

// Columna visual del byte `offset`.
int column_of_offset(const std::string& text, std::size_t offset);

// Recorta a `max_width` columnas; si no cabe, termina en "..." (ancho 3).
std::string truncate(const std::string& text, int max_width, const char* ellipsis = "...");
```

**Tabla de anchos:**

- Ancho 0: controles `< 0x20` y `0x7F`; marcas combinantes
  `0300–036F`, `1AB0–1AFF`, `1DC0–1DFF`, `20D0–20FF`, `FE20–FE2F`;
  `200B–200F`, `FEFF`, selectores de variación `FE00–FE0F`, `E0100–E01EF`.
- Ancho 2: `1100–115F`, `2329–232A`, `2E80–303E`, `3041–33FF`,
  `3400–4DBF`, `4E00–9FFF`, `A000–A4CF`, `AC00–D7A3`, `F900–FAFF`,
  `FE10–FE19`, `FE30–FE6F`, `FF00–FF60`, `FFE0–FFE6`,
  `1F000–1FAFF` (emojis), `20000–2FFFD`, `30000–3FFFD`.
- Todo lo demás: 1.
- Los rangos “ambiguous” de East Asian Width se tratan como 1; el ancho real
  depende del terminal y no se puede detectar sin consultarlo. Documentar.

**Renderizado:**

- `TermChar` gana `bool continuation = false` (D4).
- `put_text`: avanza por `codepoint_width`; omite ancho 0; si un ancho 2 no
  cabe en el clip restante, escribe espacio en la celda y no dibuja el glyph;
  marca la celda siguiente como `continuation`.
- `put_char` con un ancho 2: escribe el glyph en `pos`, marca `pos+1` como
  continuación. Si `pos+1` cae fuera del buffer/clip, dibuja espacio.
- Sobrescritura: escribir en una celda `continuation` debe convertir la celda
  líder en espacio (y limpiar la marca); escribir en una líder ancha debe
  limpiar su continuación. Sin esto quedan mitades de glyph.
- `fill_rect` y `draw_box` siguen usando `put_char`, así que heredan la
  limpieza.
- Los backends **saltan** las celdas `continuation` al emitir; el terminal ya
  avanza dos columnas al escribir el glyph ancho.

**Controles:**

- `Label`/`Button`: wrapping y recorte por columnas. `TextWrap::wrap` ya usa
  `text_width`; al delegar `text_width` en `TextWidth::string_width` queda
  correcto sin tocar el algoritmo. Revisar el caso “palabra más ancha que
  `max_width`”: hoy se emite entera y desborda; con anchos 2 puede desbordar
  dos columnas. Mantener la semántica y documentar.
- `LineEdit`: caret y scroll horizontal por columnas. `count_codepoints` se
  sustituye por `column_of_offset`; `codepoint_offset` por
  `offset_for_column`. El caret sigue siendo un byte offset.
- `ListView`: truncado de filas y `draw_row` por columnas (no por codepoints).
- `Graph`: sigue usando celdas; no necesita cambios salvo que se quiera
  alinear etiquetas en el futuro.

**Pruebas:**

- `tests/text_width.cpp`: ASCII, español, CJK, emoji, combinantes, controles,
  malformados; `string_width` coincide con `measure_text().x`.
- Extender `tests/text_rendering.cpp`: dibujo de un CJK (2 celdas, segunda
  marcada), recorte en el borde derecho, ancho 0 omitido, sobrescritura de una
  mitad.
- Extender `tests/line_edit.cpp`: caret y scroll con un texto que mezcla ASCII
  y CJK.
- Extender `tests/listview.cpp`: truncado de una fila ancha.

**Riesgo principal:** la tabla de anchos es datos. Se mantiene a mano, con
comentarios que citen el bloque Unicode; no se genera en build (sin
dependencias). Un rango olvidado se ve como una columna de más o de menos; los
tests cubren los bloques grandes, no cada codepoint.

### NODE-08 — `GridContainer`

**Archivos:** `include/guayaba/Nodes/UI/GridContainer.hpp`,
`src/Nodes/UI/GridContainer.cpp`; pruebas en `tests/containers.cpp`.

**Diseño:**

- `columns <= 0` → 1.
- Anchos de columna = máximo mínimo de los `Control` de esa columna; altos de
  fila = máximo mínimo de los `Control` de esa fila.
- Sin growers: bloque = tamaño de la grilla; se offsetea con
  `content_alignment` dentro del rect (misma fórmula que `Container::content_rect`).
- Con growers: el bloque ocupa el rect completo. El sobrante se reparte por
  igual entre las **columnas** que contienen algún hijo con `grow_x == Both`
  y entre las **filas** que contienen algún hijo con `grow_y == Both`;
  el resto va a la primera. Es el mismo criterio que `HBox`/`VBox`.
- Hijos no `Control`: se colocan contra el bloque completo y no aportan
  mínimo (igual que `Container`); se documenta que varios se solapan.
- Mínimo: suma de columnas + `h_separation * (n-1)`, suma de filas +
  `v_separation * (m-1)`, con el suelo de `Control::get_minimum_size()`.

**Pruebas:** 1/2/N columnas, mínimos, separaciones, growers, alineación,
hijos no `Control`, `columns <= 0`.

### NODE-09 — `MarginContainer`

**Archivos:** `include/guayaba/Nodes/UI/MarginContainer.hpp`,
`src/Nodes/UI/MarginContainer.cpp`; pruebas en `tests/containers.cpp`.

**Diseño:**

- `set_margins(EdgeSize)` normaliza cada inset a `>= 0`.
- `content_rect = Rect{Vec2{left, top}, Vec2{w-left-right, h-top-bottom}}`
  (clampeado a 0 por `Rect`).
- Mínimo = mínimo de `Container` (máximo de hijos) + márgenes.
- `update_layout`: `resolve_rect`, calcular content, `place_child` para todos.
- No dibuja nada; `on_draw` solo llama a `Control::on_draw`.

**Pruebas:** layout con márgenes, mínimo con/sin hijos, márgenes negativos,
hijos no `Control`.

### NODE-02 — `ProgressBar`

**Archivos:** `include/guayaba/Nodes/UI/ProgressBar.hpp`,
`src/Nodes/UI/ProgressBar.cpp`; pruebas en `tests/basic_controls.cpp`.

**Diseño:**

- `value` clampeado a `[min, max]`; `set_range` re-clampa y emite
  `value_changed` si el valor efectivo cambia.
- Rango degenerado (`max <= min`): barra vacía, sin división por cero.
- `cells = floor(content.width * ratio)` clampeado a `[0, width]`.
- Texto: `text` si no está vacío; si no, porcentaje con `show_percentage`;
  centrado y truncado por columnas.
- Indeterminado: `update(delta_time)` acumula una fase y calcula la posición
  con `fmod`; el bloque mide `max(1, width/4)` (25% del ancho, mínimo 1). Se
  desplaza de izquierda a derecha en bucle. Llamar a
  `Node::on_update(delta_time)` al final.
- `get_minimum_size = {10, 1} + frame`.
- Señal `value_changed(double)` declarada en el constructor.

**Pruebas:** clamp, rango degenerado, celdas para varios anchos/ratios, señal
solo al cambiar, animación con `delta_time`.

### NODE-03 — `Spinner`

**Archivos:** `include/guayaba/Nodes/UI/Spinner.hpp`,
`src/Nodes/UI/Spinner.cpp`; pruebas en `tests/basic_controls.cpp`.

**Diseño:**

- Frames por defecto `{"|", "/", "-", "\\"}`.
- `interval <= 0` → intervalo por defecto (0.1 s).
- `update(delta_time)`: si `running`, acumula; avanza
  `floor(accumulator / interval)` frames y conserva el resto con `fmod` (o
  resta en bucle con tope). Llamar a `Node::on_update`.
- `frames` vacío: no dibuja nada (pero llama a `Control::on_draw`).
- Dibuja el frame actual en la esquina superior izquierda del content rect.
- Mínimo `{1,1} + frame`.

**Pruebas:** avance con delta, stop/start, lista vacía, intervalo inválido,
oculto no avanza (CORE-01).

### NODE-05 — `CheckBox`

**Archivos:** `include/guayaba/Nodes/UI/CheckBox.hpp`,
`src/Nodes/UI/CheckBox.cpp`; pruebas en `tests/basic_controls.cpp`.

**Diseño:**

- Dibujo `[x]` / `[ ]` de 3 columnas; si hay texto, un espacio y el texto
  (`[x] texto`). Sin texto, solo las 3 columnas del indicador.
- `set_glyphs(char32_t, char32_t)`: si el ancho no es 1, lanzar
  `std::invalid_argument` (es un error de configuración; el motor ya lanza en
  casos similares).
- Clic izquierdo alterna y toma foco (`FocusMode::CLICK`).
- Space/Enter alternan con foco.
- `toggled(bool)` solo al cambiar.
- Mínimo: `3 + (text.empty() ? 0 : 1 + text_width(text)) + frame.x`,
  `1 + frame.y`.
- Al final de `on_draw`, llamar a `Control::on_draw`.

**Pruebas:** clic, teclado, señal solo al cambiar, texto vacío, glifos
personalizados, mínimo.

### NODE-12 — `Timer`

**Archivos:** `include/guayaba/Nodes/Timer.hpp`,
`src/Nodes/Timer.cpp`; pruebas en `tests/basic_controls.cpp`.

**Diseño:**

- `Node` puro (no `Control`).
- `wait_time <= 0` → `0.001`.
- `update(dt)`: si `!is_visible_in_tree()`, llamar a `Node::on_update(dt)` y
  salir. Si corre, acumular; al superar `wait_time`, emitir `timeout`,
  incrementar `ticks`; si `one_shot`, parar; si no, restar `wait_time` y
  repetir (con un tope de iteraciones por frame para no colgarse con
  `wait_time` mínimo y un delta enorme). Llamar a `Node::on_update(dt)` al
  final.
- `start()` / `start(wait_time)`: ponen el acumulador a cero y `running =
  true`; **no** reinician `ticks`.
- `stop()` / `is_stopped()`.
- `get_time_left()`: `wait_time - acumulado` cuando corre; el restante
  congelado cuando está parado.
- `get_ticks()`.
- `autostart`: override de `enter_tree()` que llama primero a
  `Node::enter_tree()` y luego arranca.
- Señal `timeout()` declarada en el constructor.

**Pruebas:** one-shot, repetitivo, deltas variables, stop/start, autostart,
`wait_time` inválido, `get_time_left()` parado, oculto no avanza.

### NODE-01 — `Table`

> **APLAZADO en la revisión 3.** Depende de CORE-04. Se conserva el diseño
> para cuando se retome el ancho real.

**Archivos:** `include/guayaba/Nodes/UI/Table.hpp`,
`src/Nodes/UI/Table.cpp`, `include/guayaba/Nodes/UI/TextAlign.hpp`,
`tests/table.cpp`.

**Diseño:**

- `TableColumn { title, min_width, weight, align }`.
- `set_columns`/`set_rows`/`set_cell_text`; `set_cell_text` fuera de rango:
  no-op (coherente con `ListView::set_item_color`); documentar.
- Sin columnas: no se dibujan datos; el mínimo es solo el marco. Documentar
  (no se autogeneran columnas).
- Anchos:
  1. `max(min_width, text_width(title))`;
  2. sobrante repartido entre `weight > 0` en proporción al peso, resto a la
     primera;
  3. sin pesos, el sobrante queda a la derecha;
  4. si los mínimos exceden el ancho, no se encogen: el dibujo se recorta por
     la derecha.
- Cabecera opcional de 1 fila; separación configurable.
- `visible_count = content.height - header_rows`; scroll clampeado.
- Selección como `ListView`: `apply_selection` emite `selection_changed` solo
  al cambiar y asegura visibilidad; `-1` = ninguna.
- Entrada: clic selecciona + foco; rueda; Up/Down; Home/End; PageUp/PageDown
  (página = `max(1, visible-1)`); Enter emite `row_activated`.
- Dibujo: banda de selección de ancho completo (incluidos huecos entre
  columnas), color por fila, cabecera con colores propios, truncado con `...`
  por columnas y alineación dentro de la celda.
- Señales `selection_changed(int)`, `row_activated(int)` en el constructor.
- Mínimo: suma de mínimos + separaciones + frame; alto = cabecera + 1 fila +
  frame.

**Pruebas:** reparto con/sin pesos, truncado ASCII y ancho, selección/scroll/
clamp, Home/End/PageUp/PageDown, clic y rueda, señales, smoke de dibujo.

---

## 5. Fase 2 — Entrada y composición (alcance vigente)

### NODE-04 — `Chart` multi-serie

> **APLAZADO en la revisión 3.** Depende de CORE-04. Se conserva el diseño
> para cuando se retome el ancho real.

**Archivos:** `include/guayaba/Nodes/UI/Chart.hpp`,
`src/Nodes/UI/Chart.cpp`, `tests/chart.cpp`.

**Diseño:**

- `ChartSeries { name, values, color }`; `set_series`/`add_series`/
  `clear_series`/`get_series`.
- `capacity`: se aplica a la **ventana visible** (no muta los vectores del
  llamador); documentar. Si se prefiere que recorte al añadir, hace falta un
  `push_value` que no está en la especificación.
- Rango vertical: fijo si `set_range`; si no, mínimo/máximo de las series
  visibles; degenerado → banda pequeña (mismo criterio que `Graph`).
- Ventana horizontal: puntos Braille = `plot_cols * 2`. Si hay más muestras,
  las más recientes; si hay menos, se reparten sobre el ancho (espaciado
  `plot_points / n`, alineadas a la derecha como `Graph`).
- Braille: base `U+2800`; bits:
  - columna izquierda: dots 1,2,3,7 → bits 0,1,2,6;
  - columna derecha: dots 4,5,6,8 → bits 3,4,5,7.
  Cada celda acumula los puntos de todas las series; si dos series comparten
  punto, gana el color de la última dibujada. Para poder colorear por serie
  sin mezclar, se dibuja celda a celda con el color de la serie que aportó el
  último punto (limitación: un punto compartido no puede tener dos colores).
- Bresenham entre muestras consecutivas en coordenadas de puntos Braille.
- Ejes opcionales: gutter de etiquetas Y a la izquierda, fila de etiquetas X
  abajo. `y_tick_count` por defecto 4. Etiquetas formateadas con `%.1f` o
  entero si el rango es integral; ancho del gutter = etiqueta más ancha + 1.
- Leyenda opcional: **una fila por serie** en la parte inferior (decisión
  recomendada para que el color sea legible); si no cabe, se omiten las que
  sobren. Nombres truncados.
- Área de plot = content rect − gutter − fila X − filas de leyenda. Si es
  menor que 2×2 celdas, solo fondo.
- Mínimo `{12, 4} + frame`.

**Pruebas:** mapeo valor→punto Braille (casos calculados a mano), rango auto
y fijo, ventana de muestras, leyenda/etiquetas, series vacías, smoke.

### NODE-06 — `SpinBox`

**Archivos:** `include/guayaba/Nodes/UI/SpinBox.hpp`,
`src/Nodes/UI/SpinBox.cpp`, `tests/spinbox.cpp`.

**Diseño:**

- Hereda `LineEdit`. En el constructor, reservar 2 columnas derechas:
  `stylebox.set_content_margin(left, top, right + 2, bottom)`.
- `get_minimum_size = LineEdit + {2, 0}`.
- Formato: `std::ostringstream` con `std::fixed` y `setprecision(decimals)`;
  `decimals < 0` → 0.
- `set_value`: clampa, redondea a `decimals`, actualiza texto y emite
  `value_changed` solo si el valor efectivo cambió.
- Edición: override de `on_gui_input`. Primero intercepta Up/Down/PageUp/
  PageDown; el resto a `LineEdit::on_gui_input`. Para el texto, conectar
  `text_changed` en el constructor: si el texto es un número completo
  (`strtod` consume todo), actualizar valor sin reformatear mientras se
  escribe.
- Enter y `focus_exited`: reformatear y clampear. `LineEdit` ya emite
  `text_submitted` en Enter; `focus_exited` es una señal de `Control`.
- Clic en la zona de flechas: `on_gui_input` comprueba si el press cae en las
  2 columnas derechas del content rect; mitad superior incrementa, inferior
  decrementa.
- `wrap`: al pasar del máximo, mínimo, y viceversa.
- `step <= 0` → `1e-9` (positivo mínimo razonable); documentar.
- `max <= min`: modo lectura con el mínimo; ignorar edición y flechas.
- Mínimo de `LineEdit` + 2.

**Pruebas:** parseo/formato, clamp/wrap, flechas y PageUp/PageDown, clic en
flechas, señal solo al cambiar, valores inválidos, decimales negativos.

### NODE-10 — `TabContainer`

> **APLAZADO en la revisión 3 por alcance.** CORE-01 ya estará disponible
> (ocultar pestañas inactivas); el control no se implementa en esta revisión.

**Archivos:** `include/guayaba/Nodes/UI/TabContainer.hpp`,
`src/Nodes/UI/TabContainer.cpp`, `tests/tab_container.cpp`.

**Diseño:**

- Cada hijo `Control` es una pestaña. Solo la activa `set_visible(true)`; el
  resto `set_visible(false)`.
- `current_tab`: `-1` sin pestañas; al añadir/quitar, clampear.
- Títulos en un `std::vector<std::string>` sincronizado con el número de
  hijos; `set_tab_title` fuera de rango lanza `std::out_of_range`;
  `get_tab_title` igual. Documentar.
- Barra: `tab_bar_height` (por defecto 1), `tab_separation` (por defecto 1).
  Títulos truncados con `...`.
- Layout: `resolve_rect`; content = rect menos la barra; `place_child` solo
  para la pestaña activa. Las inactivas están ocultas y el wrapper de CORE-01
  evita su layout.
- Mínimo: ancho = máx(ancho de barra, máximo de hijos); alto = barra + mínimo
  del hijo activo (o barra si no hay).
- Dibujo: barra con títulos; pestaña activa resaltada; luego
  `Control::on_draw`.
- Entrada: `FocusMode::CLICK`; clic en una pestaña la activa; Left/Right,
  Home/End con foco. Señal `tab_changed(int)` solo al cambiar.
- Al añadir un hijo nuevo, si no hay pestaña activa, activar la primera.

**Pruebas:** activación por clic/teclado, solo la activa se dibuja, títulos
truncados, quitar hijos y acotar índice, señal.

### NODE-11 — `SplitContainer`

**Archivos:** `include/guayaba/Nodes/UI/SplitContainer.hpp`,
`src/Nodes/UI/SplitContainer.cpp`, `tests/split_container.cpp`.

**Diseño:**

- `SplitOrientation::VerticalDivider` = dos paneles lado a lado;
  `HorizontalDivider` = arriba/abajo.
- Exactamente dos hijos `Control`; los extra se ignoran (documentar); con
  menos de dos no se dibuja divisor ni se reparte.
- `split_ratio` es un `float` en `[0, 1]` sobre el **espacio libre**:

  ```text
  free  = max(0, total - divider_width - min_first - min_second)
  first = min_first + round(ratio * free)
  ```

  Si `free == 0`, el ratio se ignora y `first = min_first`; el segundo recibe
  lo que quede (posible 0). El ratio se conserva al redimensionar.
- API: `set_split_ratio(float)`, `get_split_ratio()`, señal
  `split_ratio_changed(float)`. Se emite solo cuando el ratio clampeado
  cambia.
- Divider: `divider_width` (por defecto 1); se dibuja **solo** con un
  `StyleBox` expuesto (`get_divider_stylebox()`). Por defecto el `StyleBox`
  está vacío: el divisor es invisible pero sigue siendo arrastrable.
- Arrastre: press sobre el divider → `capture_mouse()`, `dragging = true`;
  motion con captura → `delta_ratio = delta_celdas / free`; release →
  `release_mouse()`, `dragging = false`. `on_gui_input` recibe los eventos
  fuera del rect gracias a CORE-03.
- Teclado con foco (`FocusMode::CLICK`): una celda por pulsación, es decir
  `delta_ratio = 1 / free`; Left/Up reducen, Right/Down aumentan. Si
  `free == 0`, no se mueve.
- Mínimo: eje = `min_first + min_second + divider_width`; cruz = máximo.

**Pruebas:** layout en ambas orientaciones, clamp, arrastre (press/motion/
release sintéticos), teclado, señal, 0/1/3 hijos, `free == 0`, ratio
conservado tras resize.

---

## 6. Fase 3 — Tema (popups y rendimiento aplazados)

### CORE-05 — Capa de overlays

> **APLAZADO en la revisión 3 por alcance.** CORE-01 y CORE-03 ya estarán
> disponibles; la pila de overlays no se implementa en esta revisión.
> NODE-07 depende de esta adición.

**Archivos:** `include/guayaba/Scene/SceneManager.hpp`,
`src/Scene/SceneManager.cpp`, `tests/overlays.cpp`.

**API:**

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

**Estructura interna:**

```cpp
struct OverlayEntry {
    std::unique_ptr<Node> node;
    OverlayOptions options;
    NodeRef<Control> saved_focus;   // solo si modal
};
std::vector<OverlayEntry> overlays;
```

**Semántica fina:**

- `push_overlay(nullptr)` → `NodeRef<Node>()`.
- Al abrir un modal, guardar `FocusManager::get_focused()` como `NodeRef`.
- `enter_tree()` al abrir; `exit_tree()` al cerrar.
- Layout contra `Rect::from_size(renderer.get_buffer_size())`; un `Control`
  con `FullRect`/`Grow::Both` llena la pantalla; uno con anclas TopLeft
  conserva su posición/tamaño (la posición global de una raíz es su
  `local_position`).
- Dibujo después de la escena, en orden de pila.
- Entrada de arriba abajo:
  - `close_on_outside_click` y press izquierdo fuera del rect del overlay →
    cerrar y consumir el press (no llega a la escena);
  - `route_input` del overlay;
  - si es modal, parar y descartar el resto (la escena no ve nada);
  - si no es modal, seguir con el overlay inferior y luego la escena;
  - `close_on_escape`: si queda un Escape sin consumir tras el overlay,
    cerrar y borrarlo.
- Rect del overlay: `Control::get_rect()` si es `Control`; si no, el rect de
  pantalla completo (documentar).
- `pop_overlay` solo cierra la cima. Para cerrar una concreta, el diseño de la
  especificación no lo pide; se puede añadir `pop_overlay(NodeRef<Node>)` si
  `OptionButton` lo necesita (ver NODE-07).
- Cierre: `exit_tree`, mover a `enqueue_detached_deletion` (D6), restaurar
  foco si el `NodeRef` sigue vivo y `is_visible_in_tree()`.
- `change_scene` limpia overlays (y foco/captura).

**Pruebas:** overlay sobre escena (dibujo), modal bloquea, Escape/clic
exterior, orden de pila, cambio de escena limpia, restauración de foco,
cerrar desde dentro del propio overlay (sin use-after-free), overlay no modal
deja pasar el resto.

### NODE-07 — `OptionButton`

> **APLAZADO en la revisión 3.** Depende de CORE-05. Se conserva el diseño
> para cuando se retomen los overlays.

**Archivos:** `include/guayaba/Nodes/UI/OptionButton.hpp`,
`src/Nodes/UI/OptionButton.cpp`, `tests/option_button.cpp`.

**Diseño:**

- Popup = `ListView` (o `PanelContainer` + `ListView`) dentro de un overlay
  modal, posicionado debajo del botón; si no cabe, encima. Ancho = máx(ancho
  del botón, ancho del ítem más largo + frame); alto = mín(ítems, 8) + frame.
- `ListView` recibe foco al abrir; CORE-05 guarda/restaura el foco del
  `OptionButton`.
- Selección: `ListView::item_activated` → `set_selected` + `pop_overlay()`.
  Escape/clic fuera los gestiona CORE-05 con `close_on_escape` y
  `close_on_outside_click`.
- `OptionButton` guarda `NodeRef<Node> popup`; en `update`, si el ref ya no
  resuelve, `popup_open = false` (el overlay se cerró por fuera). También
  cierra si se vuelve a pulsar el botón.
- `set_selected`: `-1` se conserva; índices fuera de rango se acotan al
  último; lista vacía → `-1`.
- `selection_changed(int)` solo al cambiar.
- Dibujo: texto seleccionado o placeholder + indicador de despliegue (ASCII
  `v` para no depender de anchos).
- Mínimo: ítem más ancho + indicador + frame; alto 1 + frame.

**Pruebas:** selección/clamp, apertura/cierre por overlay, teclado, clic,
Escape y clic fuera, señal, lista vacía, reapertura.

### RES-01 — `Theme`

**Archivos:** `include/guayaba/Resources/Theme.hpp`,
`src/Resources/Theme.cpp`, `include/guayaba/Nodes/UI/Control.hpp`,
`src/Nodes/UI/Control.cpp`, y un `apply_theme` en cada control con estilo
que exista en esta revisión: `Button`, `Label`, `LineEdit`, `ListView`,
`ProgressBar`, `CheckBox`, `SpinBox`, `SplitContainer`, `PanelContainer`.
`tests/theme.cpp`. `Table`, `OptionButton` y `TabContainer` se añaden cuando
se desbloqueen.

**Diseño:**

```cpp
class Theme {
public:
    static Theme& get_default();
    void set_style(const std::string& key, StyleBox style);
    void set_color(const std::string& key, uint16_t color);
    const StyleBox& get_style(const std::string& key, const StyleBox& fallback) const;
    uint16_t get_color(const std::string& key, uint16_t fallback) const;
    bool has_style(const std::string& key) const;
    bool has_color(const std::string& key) const;
    std::uint64_t revision() const;
};

void apply_theme(Node& root, const Theme& theme);
```

- `Theme::get_default()` vacío: `get_style()`/`get_color()` devuelven el
  fallback. Así los defaults actuales no cambian.
- `get_style()` devuelve una referencia; el fallback debe sobrevivir a la
  llamada. Se documenta.
- `revision_` empieza en 0 y sube en cada `set_style`/`set_color`. No hay
  auto-aplicación: el llamador decide cuándo llamar a `apply_theme()`.
- `apply_theme(root, theme)`: recorrido recursivo; para cada `Control`,
  `control->apply_theme(theme)`; después los hijos.
- `Control::apply_theme` virtual vacío.
- Cada control lee sus claves y aplica a sus `StyleBox`/colores. Si la clave
  falta, deja el valor actual (o el fallback que decida el control).
- `set_stylebox()` manual sigue teniendo prioridad hasta el siguiente
  `apply_theme()`.
- Claves canónicas de la especificación + extensiones necesarias para los
  controles existentes (`label`, `progress_bar.fill`,
  `progress_bar.background`, `progress_bar.text`,
  `split_container.divider`). Documentar como extensiones de la lista
  “inicial”.
- Claves de `table.*`, `tab_container.*` y `option_button.*`: `TODO`
  documentado; no se implementan hasta que existan esos controles.

**Pruebas:** aplicar tema cambia colores/bordes; claves ausentes usan
fallback; recorre todo el árbol; defaults no cambian; cambiar márgenes afecta
al layout siguiente; `revision()` sube; `apply_theme` no se dispara solo.

### REN-01 — Renderizado diferencial

> **APLAZADO en la revisión 3.** Depende de CORE-04 (celdas de continuación
> de caracteres anchos). Se conserva el diseño para cuando se retome el ancho
> real.

**Archivos:** `include/guayaba/Renderer/ConsoleRenderer.hpp`,
`src/Renderer/ConsoleRenderer.cpp`, `include/guayaba/Terminal/IOSTerminal.hpp`,
`src/Terminal/LinuxTerminal.cpp`, `src/Terminal/WindowsTerminal.cpp`,
`tests/diff_rendering.cpp`.

**Diseño:**

- `ConsoleRenderer` gana:
  - `bool diff_rendering = false;`
  - `std::vector<TermChar> last_presented;`
  - `Vec2 last_presented_size{0,0};`
  - `void set_diff_rendering(bool); bool is_diff_rendering() const;`
  - `void invalidate();`
- `resize()` y `clear_buffer()` no invalidan por sí solos; `resize()` sí debe
  invalidar (cambio de tamaño). `invalidate()` limpia `last_presented`.
- `present()`:
  - sin terminal → no-op;
  - diff desactivado, primer frame, tamaño distinto o `last_presented` vacío →
    `present_buffer` completo y copia;
  - diff activado → calcular spans por fila comparando `character`, `fg`,
    `bg` y `continuation`; fusionar celdas contiguas; ajustar para no empezar
    ni terminar en una celda `continuation` (incluir la líder y la
    continuación juntas);
  - llamar `terminal->present_spans(...)`; copiar el buffer a
    `last_presented`.
- `IOSTerminal::present_spans` con fallback a `present_buffer` (D5).
- Linux: por span, posicionar cursor, emitir runs de color y glyphs saltando
  `continuation`; resetear color al final del span.
- Windows: por span, `WriteConsoleOutputW` con una región `SMALL_RECT` de una
  fila; construir `CHAR_INFO` del ancho del span. Validar a mano con CJK y
  emojis; si no es fiable, el fallback completo sigue disponible.
- `set_diff_rendering(false)` vuelve al comportamiento completo y limpia el
  estado.

**Pruebas:** primer frame completo; frame sin cambios no escribe celdas
(`present_spans` con vector vacío o sin llamada); cambio de una celda genera
un span; cambio solo de color se detecta; resize invalida; un carácter ancho
no se separa de su continuación; `invalidate()` fuerza completo.

---

## 7. Adiciones diferidas

### 7.1 Aplazadas en la revisión 3

Estas adiciones de la especificación no se implementan en el alcance vigente.
No se rechazan: se retoman cuando se desbloqueen.

| ID | Adición | Se desbloquea con |
|---|---|---|
| CORE-04 | Ancho real de texto | Decisión de producto |
| CORE-05 | Capa de overlays | Decisión de alcance; CORE-01 y CORE-03 ya disponibles |
| NODE-01 | `Table` | CORE-04 |
| NODE-04 | `Chart` multi-serie | CORE-04 |
| NODE-07 | `OptionButton` | CORE-05 |
| NODE-10 | `TabContainer` | Decisión de alcance; CORE-01 ya disponible |
| REN-01 | Renderizado diferencial | CORE-04 |

Al retomarlas, el orden natural es CORE-04 → NODE-01/NODE-04/REN-01 y
CORE-05 → NODE-07; NODE-10 solo necesita CORE-01. El resto del plan no las
contradice: los hooks de §0 dejan los puntos de extensión preparados.

### 7.2 Adiciones de la especificación fuera de alcance desde el inicio

No se implementan en este plan. Se dejan documentadas para que el diseño no
las contradiga:

- **DIF-01 `Slider`**: reutilizará CORE-03; el patrón de `SplitContainer` es
  el mismo (press → capture → motion → release).
- **DIF-02 `Dialog`**: reutilizará CORE-05, `Table` y `ProgressBar`.
- **DIF-03 `Tooltip`**: CORE-05 no modal + `Timer`.
- **DIF-04 `RichTextLabel`**: CORE-04 y los helpers de truncado.
- **DIF-05 Portapapeles**: nueva operación en `IOSTerminal` detrás de
  `src/Terminal/` (OSC 52 / consola Win32).
- **DIF-06 Color extendido**: cambiar `TermChar` a un color de 256/24 bits;
  incompatible con la representación actual de `uint16_t`, requiere diseño
  aparte.

---

## 8. Trabajo opcional recomendado (no bloquea)

1. **Migrar `ScrollView` a CORE-03.** Hoy su arrastre funciona con
   `dragging` + `can_receive_input`. Una vez exista `capture_mouse()`, se
   puede simplificar y ganar consistencia. Riesgo: cambia el comportamiento
   de un control existente; hacerlo en un commit aparte, con los tests de
   `ScrollView` (hoy no hay) como red.
2. **Tests de `ScrollView`, `Button`, `Label`, `Graph`.** La Fase 1 añade
   muchos patrones nuevos; conviene cubrir los controles existentes antes de
   refactorizarlos.
3. **Arreglar la guía `docs/GUIA_UI.md`.** Su tabla de trampas dice “la rueda
   no hace nada” y “el motor descarta los eventos de rueda”; eso ya no es
   cierto (AGENTS.md y `ListView`/`ScrollView` lo desmienten). Actualizar al
   tocar documentación.

---

## 9. Matriz de pruebas y CMake

Los tests se agrupan por familia, con un ejecutable por archivo. Se añaden
bloques `add_executable` explícitos, como los actuales:

```cmake
if(GUAYABA_BUILD_TESTS)
    # ... los 7 existentes ...

    add_executable(frame_order tests/frame_order.cpp)
    target_link_libraries(frame_order PRIVATE GuayabaTUIEngine)

    add_executable(visibility tests/visibility.cpp)
    target_link_libraries(visibility PRIVATE GuayabaTUIEngine)

    add_executable(mouse_capture tests/mouse_capture.cpp)
    target_link_libraries(mouse_capture PRIVATE GuayabaTUIEngine)

    add_executable(deferred_calls tests/deferred_calls.cpp)
    target_link_libraries(deferred_calls PRIVATE GuayabaTUIEngine)

    add_executable(containers tests/containers.cpp)
    target_link_libraries(containers PRIVATE GuayabaTUIEngine)

    add_executable(basic_controls tests/basic_controls.cpp)
    target_link_libraries(basic_controls PRIVATE GuayabaTUIEngine)

    add_executable(spinbox tests/spinbox.cpp)
    target_link_libraries(spinbox PRIVATE GuayabaTUIEngine)

    add_executable(split_container tests/split_container.cpp)
    target_link_libraries(split_container PRIVATE GuayabaTUIEngine)

    add_executable(theme tests/theme.cpp)
    target_link_libraries(theme PRIVATE GuayabaTUIEngine)
endif()
```

Contenido:

| Ejecutable | Cubre |
|---|---|
| `frame_order` | Orden del frame y cambio de escena |
| `visibility` | CORE-01 completo |
| `mouse_capture` | CORE-03 |
| `deferred_calls` | CORE-02 (a través de `run_frame`) |
| `containers` | `GridContainer` y `MarginContainer` |
| `basic_controls` | `ProgressBar`, `Spinner`, `CheckBox`, `Timer` |
| `spinbox` | `SpinBox` |
| `split_container` | `SplitContainer` |
| `theme` | `Theme` |

Los tests siguen el estilo existente: `assert()`, sin `ctest`, mensaje final
`"<nombre>: all checks passed."`.

Tests de adiciones aplazadas que **no** se crean ahora: `text_width`, `table`,
`chart`, `tab_container`, `overlays`, `option_button` y `diff_rendering`.

Tests existentes: no se amplían en esta revisión (el ancho sigue siendo por
codepoints). La captura se cubre en `mouse_capture.cpp`; no hace falta tocar
`input_routing.cpp`.

---

## 10. Documentación

`README.md` (español, es la especificación real) gana una sección por
adición del alcance vigente, después de “Contenedores” y antes de
“ScrollView”, o agrupadas:

1. Visibilidad (incluye la migración a `on_update`/`on_draw`/etc.).
2. Llamadas diferidas.
3. Captura de ratón.
4. `ProgressBar` y `Spinner`.
5. `CheckBox`.
6. `GridContainer` y `MarginContainer`.
7. `Timer`.
8. `SpinBox`.
9. `SplitContainer`.
10. `Theme`.

Cada sección: propósito, ejemplo mínimo, API principal, semántica de layout,
entrada y señales, y limitaciones. Actualizar además:

- “Señales que ya emite el motor” con `value_changed`, `toggled`,
  `timeout` y `split_ratio_changed`.
- “Estructura” con los nuevos archivos.
- `docs/GUIA_UI.md` con una sección de widgets nuevos.
- `include/guayaba/Guayaba.hpp` con todos los headers públicos nuevos.

**Momento:** la documentación se escribe al cerrar cada fase, en un commit
propio, no en el commit de cada adición. El commit de la adición lleva código
y tests; el de cierre de fase consolida README y guía.

**Documentación aplazada:** las secciones de ancho real, overlays, `Table`,
`Chart`, `TabContainer`, `OptionButton` y renderizado diferencial se escriben
cuando se retomen esas adiciones. No se documenta comportamiento que el motor
todavía no tiene.

---

## 11. Riesgos y mitigaciones

| Riesgo | Impacto | Mitigación |
|---|---|---|
| `run_frame()` cambia el orden del frame | Regresión global | Refactor sin cambio semántico + `tests/frame_order.cpp` + los 7 tests actuales |
| Refactor a wrappers `on_*` | Se olvida un override o se llama al wrapper desde dentro | `update` no virtual: un `override` viejo no compila. Las llamadas a la base deben ser `Node::on_*`/`Control::on_*`; revisar recursión en `on_*` |
| Visibilidad por ancestros | Coste O(profundidad) por nodo y fase | Aceptable en árboles de UI; cachear más adelante si se mide |
| Capturador destruido durante el frame | Puntero colgante | Autoridad por id + resolución en `NodeRegistry`; test de destrucción |
| `SplitContainer` con `free == 0` | División imposible o negativa | Clamp: `first = min_first`, segundo recibe el resto (posible 0); test |
| `SplitContainer` arrastra fuera del rect | El divisor se queda “pegado” | CORE-03 + test press/motion/release con el puntero fuera |
| `Timer` oculto | Avanzaría si el guard falla | CORE-01 ya está; test explícito de oculto |
| Llamadas diferidas con punteros crudos | Dangling | Documentar `NodeRef`; ejemplo en README |
| Estado global entre tests (foco, captura, cola) | Tests que se contaminan | Fixture que limpia todo; `FocusManager::clear()`, `release_mouse()`, drenar la cola |
| `Theme` con ciclos de inclusión | No compila | D7: forward declarations y definiciones en `.cpp` |
| `Theme` con claves de controles aplazados | Documentación incompleta | Dejar `TODO` explícito; no inventar claves para nodos que no existen |
| `CheckBox` de 3 columnas | Se desvía de la spec | Documentar la decisión y cubrir el mínimo con/sin texto |
| Tests en Release pasan en vacío | Falsa confianza | Mantener `CMAKE_BUILD_TYPE` vacío; documentar en README de tests |

Riesgos de las adiciones aplazadas (anchos, overlays, diff, `Table`, `Chart`,
`TabContainer`, `OptionButton`): se conservan en sus secciones y se activan
cuando se retomen.

---

## 12. Orden, dependencias y esfuerzo

```
F0.5 run_frame ──┬─> CORE-02
                 └─> CORE-03 ──> NODE-11

CORE-01 (wrappers on_*) ──> todos los controles nuevos
                        └──> CORE-03 (captura exige visibilidad)

Independientes: NODE-02, NODE-03, NODE-05, NODE-06,
               NODE-08, NODE-09, NODE-12, RES-01

Aplazado:
  CORE-04 ──> NODE-01, NODE-04, REN-01
  CORE-05 ──> NODE-07
  NODE-10 (CORE-01 ya disponible; aplazado por alcance)
```

Esfuerzo relativo del alcance vigente (no son días; es el tamaño de la
especificación):

| Bloque | Tamaño | Motivo |
|---|---|---|
| F0.5 | M | Refactor del bucle + test de orden |
| CORE-01 | M/L | Refactor de wrappers en todos los nodos + visibilidad |
| CORE-02 | S/M | Mutex + swap + test de hilos |
| CORE-03 | M | Singleton por id + integración con el frame |
| NODE-02 | S | Un nodo acotado |
| NODE-03 | S | Un nodo acotado |
| NODE-05 | S | Un nodo acotado |
| NODE-06 | M | Herencia de `LineEdit` + formato |
| NODE-08 | S | Layout de grilla |
| NODE-09 | S | Layout con márgenes |
| NODE-11 | M | Layout propio + arrastre con captura |
| NODE-12 | S | Un nodo acotado |
| RES-01 | L | Toca todos los controles existentes |

Aplazados: CORE-04 (L), CORE-05 (L), NODE-01 (L), NODE-04 (L), NODE-07 (M),
NODE-10 (M), REN-01 (M).

---

## 13. Criterios de aceptación por fase

**Fase 1:**

- `run_frame()` no cambia el orden ni el comportamiento por defecto.
- CORE-01 está completo: un nodo oculto no se actualiza, no se layouta, no
  recibe entrada, no se dibuja, no aporta al mínimo y no es focusable. El
  foco se libera solo si estaba dentro del subárbol. La captura se libera al
  ocultar.
- La migración a `on_update`/`on_update_layout`/`on_route_input`/
  `on_route_unhandled_input`/`on_draw` está documentada y todos los nodos del
  repo la usan.
- La captura funciona fuera del rect, se libera al destruir/ocultar/cambiar
  escena y no deja punteros colgantes.
- Las llamadas diferidas son thread-safe, FIFO y se drenan antes del layout.
- `GridContainer`, `MarginContainer`, `ProgressBar`, `Spinner`, `CheckBox` y
  `Timer` compilan y tienen test.
- Pasan `frame_order`, `visibility`, `mouse_capture`, `deferred_calls`,
  `containers`, `basic_controls` y los 7 tests existentes.

**Fase 2:**

- `SpinBox` formatea, clampa, envuelve y emite solo al cambiar.
- `SplitContainer` arrastra con captura, respeta mínimos y conserva el ratio
  al redimensionar.
- Pasan `spinbox` y `split_container`.

**Fase 3:**

- `Theme` aplica colores/bordes sin cambiar los defaults, con claves para los
  controles existentes. Las claves de `Table`, `TabContainer` y
  `OptionButton` quedan como `TODO` hasta que existan.
- Pasa `theme`.
- Todo sigue compilando sin dependencias externas y sin cabeceras de
  plataforma en `include/`.

**Aplazado (no exigible en esta revisión):** ancho real, overlays, `Table`,
`Chart`, `TabContainer`, `OptionButton` y renderizado diferencial. Sus
criterios de aceptación se retoman con sus secciones.

---

## 14. Decisiones cerradas y pendientes

**Cerradas en la entrevista:** ver la tabla de §0.2. No hace falta volver a
preguntarlas.

**Pendientes menores** (si no hay respuesta, se implementa la recomendada):

| Tema | Recomendación | Alternativas |
|---|---|---|
| `ScrollView` y CORE-03 | No migrarlo en este plan | Migrarlo en la Fase 1 |
| Claves de tema extra | Aceptarlas como extensiones | Ceñirse a la lista de la spec |
| Flags de `GUAYABA_SANITIZE` | `-fsanitize=address,undefined -fno-omit-frame-pointer` en compilación y enlace | Solo ASan; flags configurables |
| `SpinBox` con `step <= 0` | Normalizar a `1e-9` | Normalizar a `1.0` |
| `CheckBox` con glyph de ancho ≠ 1 | Lanzar `std::invalid_argument` | Ignorar y conservar el anterior |
| Emisión de `split_ratio_changed` | Cuando cambia el ratio clampeado | Cuando cambia el tamaño efectivo del primer panel |
| Nombres de claves de color | `progress_bar.fill`, `progress_bar.background`, `progress_bar.text`, `split_container.divider` | Otros nombres |

**Aparcadas con las adiciones aplazadas:** `TermChar::char32_t`, `Table` sin
columnas, `Chart` con `capacity` y leyenda, y las claves de tema de `Table`,
`TabContainer` y `OptionButton`. Se retoman al desbloquear CORE-04 y sus
nodos.
