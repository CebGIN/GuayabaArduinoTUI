# Guia: hacer una interfaz con GuayabaTUIEngine

Guia practica para montar UI con el motor: arbol de nodos, layout, widgets,
estilos, logica propia y las trampas que mas veces salen. `README.md` sigue
siendo la referencia detallada de cada subsistema; esto es el camino corto para
tener algo en pantalla y no romperlo despues.

```cpp
#include <guayaba/Guayaba.hpp>
using namespace guayaba;
```

## 0. Montar el proyecto

```cmake
add_subdirectory(external/GuayabaTUIEngine)
target_link_libraries(mi_app PRIVATE GuayabaTUIEngine::GuayabaTUIEngine)
```

C++17 se propaga solo: no hace falta `set(CMAKE_CXX_STANDARD 17)` en el
consumidor. No hay dependencias externas.

```bash
cmake -S . -B build && cmake --build build
```

El programa mas pequeno que abre una interfaz:

```cpp
int main() {
    SceneManager::get_instance().change_scene(crearEscena());
    SceneManager::get_instance().start_running();
    return 0;
}
```

`start_running()` no devuelve hasta que alguien llame a
`SceneManager::get_instance().stop_running()`. Crea el terminal de la plataforma,
lo pone en raw mode y arranca el bucle. El patron recomendado es que la escena se
construya en una funcion que devuelve `std::unique_ptr<Node>`.

## 1. El frame, en orden exacto

`SceneManager::run_frame(renderer, events)` hace, en este orden:

| Paso | Que ocurre |
|---|---|
| 1 | Aplica el cambio de escena pendiente: `exit_tree` de la vieja, `enter_tree` de la nueva |
| 2 | `clear_buffer()`: el back buffer se limpia |
| 3 | `drain_deferred_calls()`: corre lo encolado con `call_deferred()` |
| 4 | `update_layout(rect)` de cada nodo: aqui se resuelven los rects |
| 5 | `Control::route_captured_input(events)`: el capturador ve el raton primero |
| 6 | `route_input(events)`: el arbol consume lo que quiera |
| 7 | `route_unhandled_input` + bus `unhandled_input`: lo que nadie consumio |
| 8 | `process_scene()`: `update(dt)` de cada nodo (y `on_process` de los scripts) |
| 9 | `draw(renderer, clip)`: se pinta en el back buffer |
| 10 | `queue_free()` y `free()` se hacen efectivos (vaciado diferido) |
| 11 | `present()`: el buffer se vuelca al terminal |

`start_running()` anade lo que necesita terminal: `Input::refresh_input()` antes
de `run_frame`, el `resize` contra la pantalla real y el sleep de `target_fps`.

Tres consecuencias que hay que tener en la cabeza:

- **El layout va antes que la entrada.** Un hit-test usa el rect que se va a
  dibujar en ese mismo frame, no el del anterior. El primer frame ya tiene rect.
- **La entrada va antes que `update`.** Un control que actuo sobre una tecla ya
  lo hizo antes de que un script lea su estado en ese frame.
- **Respeta el orden al sobrescribir.** Las cinco fases son wrappers no
  virtuales: sobrescribe `on_update`, `on_update_layout`, `on_route_input`,
  `on_route_unhandled_input` u `on_draw`, y llama a la base
  (`Node::on_update(dt)` / `Control::on_draw(...)`). Llamar al wrapper desde el
  hook entra en recursion.

## 2. Quien es dueno de que

> Un nodo pertenece a quien lo creo hasta que lo entrega, y al arbol desde ese
> momento.

| Operacion | Quien queda como dueno |
|---|---|
| `add_child<T>(...)` | el arbol |
| `remove_child(idx)` | tu, mediante el `unique_ptr` que devuelve |
| `change_scene(std::move(root))` | el `SceneManager` |
| `take_scene()` | tu, otra vez |

- `remove_child()` recibe el **indice** (`child_index()`), devuelve
  `std::unique_ptr<Node>` y no destruye nada. Si no te quedas con el puntero, el
  subarbol se destruye con el. Indice fuera de rango lanza `std::out_of_range`.
- No existe `reparent()`: es `remove_child()` + `add_child()`. Ojo, que volver a
  anadirlo al **mismo** padre lo pone al final y cambia el orden de dibujo.
- `steal()` hace lo mismo desde el lado del nodo. Una raiz no se puede robar.
- `free()` desparenta al instante y se destruye en el vaciado del final del
  frame. `queue_free()` sigue parenteado y dibujando hasta ese vaciado, como en
  Godot. **Ambos solo tienen efecto con el bucle corriendo**: llamados fuera,
  el nodo se queda pendiente para siempre.
- La raiz no se puede liberar a si misma: `take_scene()` o
  `change_scene(nullptr)`.

```cpp
std::unique_ptr<Node> seccion = root->remove_child(panel->child_index());
otro->add_child(std::move(seccion));
```

Nada te devuelve un puntero crudo. Toda referencia es un `NodeRef<T>` (8 bytes,
guarda un id): `get()` devuelve `nullptr` en cuanto el nodo se destruye.

```cpp
NodeRef<Button> boton = panel->add_child<Button>("ok");
if (auto* b = boton.get()) b->set_text({"Aceptar"});   // comprobado, no colgado
```

Las rutas se resuelven contra el arbol, no se guardan, asi que sobreviven a mover
un nodo de sitio:

```cpp
auto titulo = root->get_node<Label>("fondo/titulo");           // lanza si no existe
auto quizas = root->get_node_or_null<Label>("fondo/quizas");   // vacio si no existe
```

Los nombres de hermanos se hacen unicos: dos hijos llamados `box` quedan como
`box` y `box@2`. Un nombre no puede contener `/`.

## 3. Colocar: anchors, Grow y contenedores

`Control` recibe un rectangulo del padre (la consola entera en la raiz) y
convierte sus anchors en posicion y tamano dentro de el:

- `anchor_left` / `anchor_top` / `anchor_right` / `anchor_bottom`: ratios, 0.0 =
  borde inicial, 1.0 = borde final. Los cuatro son independientes.
- `set_anchor_preset(AnchorPreset)`: escribe las combinaciones con nombre
  (`TopLeft`, `Center`, `FullRect`, ...). `FullRect` pone ademas `Grow::Both` en
  los dos ejes, que es lo que hace que ocupe algo.
- `Grow::None` guarda el tamano y lo centra en el rect de anchors; `Begin` /
  `End` lo pegan a un borde; `Both` lo estira a todo el rect de anchors.
- `set_size({w,h})` es el tamano pedido; `set_custom_minimum_size({w,h})` es el
  suelo (un hijo de `HBox`/`VBox` reserva exactamente su minimo).

```cpp
NodeRef<Control> caja = root->add_child<Control>("caja", Vec2{0, 0});
caja->set_anchor_preset(AnchorPreset::FullRect);
caja->set_clip_children(true);      // lo que se salga de caja se corta
```

`set_clip_children(true)` no recorta el dibujado del propio nodo, sino el de sus
hijos. El clipping se pasa hacia abajo por el `clip` de `draw()`.

### Los contenedores

| Nodo | Que hace con sus hijos |
|---|---|
| `Container` | Los apila todos en el centro, encima unos de otros |
| `HBox` | Una celda por hijo, en fila; anchos se suman, la mas alta manda |
| `VBox` | Una celda por hijo, en columna; alturas se suman, la mas ancha manda |
| `PanelContainer` | Estira el hijo dentro del marco y dibuja el marco |
| `ScrollView` | Un `PanelContainer` cuyo contenido se desplaza |
| `GridContainer` | Una celda por hijo en N columnas; cada columna/fila mide el mayor minimo |
| `MarginContainer` | Resta un margen por los cuatro lados y da el resto al hijo |

Tres reglas que valen para todos:

1. **El contenedor es dueno de la posicion de sus hijos.** Reescribe
   `local_position` en cada paso de layout. Un hijo dentro de un contenedor no
   conserva la posicion absoluta que le pusiste; lo que se conserva es su
   posicion dentro de la celda que le toco. No acumula desplazamiento: cada paso
   quita el anterior antes de aplicar el siguiente.
2. **El hijo sigue siendo dueno de como llena su celda.** Un `HBox` decide el
   ancho de la celda; el hijo decide si se estira a toda su altura con
   `Grow::Both` o el preset `FullRect`.
3. **Solo los hijos `Control` aportan a `get_minimum_size()`.** Un
   `NodeTextMatrix` no tiene minimo que reportar, asi que no reserva sitio
   (aunque el contenedor si lo mueve al centrar el bloque).

`HBox` y `VBox` anaden `set_separation(n)`: el hueco va entre celdas, nunca
antes de la primera ni despues de la ultima. `Container` y amigos anaden
`set_content_alignment(...)` (`Begin`, `Center` por defecto, `End`) para colocar
el bloque de hijos dentro del propio rect: un `VBox` con `Begin` apila desde
arriba; con `Center` centra la columna.

```cpp
NodeRef<VBox> columna = panel->add_child<VBox>("columna", Vec2{0, 0});
columna->set_anchor_preset(AnchorPreset::FullRect);
columna->set_separation(1);
columna->set_content_alignment(ContentAlignment::Begin);
```

Si sobra espacio y algun hijo tiene `Grow::Both` en el eje del contenedor, el
sobrante se reparte entre esos hijos en partes iguales (el resto va al primero).
Con ninguno, el sobrante se queda vacio y lo decide la alineacion.

`GridContainer` usa `set_columns(n)` (cero o menos se normaliza a 1) y
`set_h_separation()`/`set_v_separation()`. Las columnas y filas se dimensionan
por el mayor minimo que contienen. El sobrante solo lo absorben las columnas o
filas con un hijo `Grow::Both` en ese eje; los hijos que no son `Control`
reciben el rect entero y no aportan minimo.

`MarginContainer` usa `set_margins(izq, arriba, der, abajo)`. Su minimo es el
mayor de los hijos mas los margenes; sin hijos, los margenes solos. Los valores
negativos se normalizan a cero y no dibuja nada.

## 4. Widgets

### Label

`Control` con texto dentro de un `StyleBox`:

```cpp
NodeRef<Label> titulo = panel->add_child<Label>("titulo");
titulo->set_text({"Elige una opcion"});   // '\n' es salto de linea duro
titulo->set_text_color("CYAN");
titulo->set_background_color("BLACK");
titulo->set_fit_content(true);
```

- El texto se envuelve al ancho del contenido. Una palabra mas ancha que la caja
  **no** se parte: se sale, y el clip del ancestro que recorte mas cercano es
  quien la corta.
- **No hay alineacion de texto.** Se pinta desde la esquina superior izquierda
  del content rect; centrar es cosa de anchors y contenedores.
- Sin `fit_content` un `Label` no tiene minimo propio: se adapta al ancho que le
  den y recorta lo que no quepa. Con `fit_content(true)` reporta el tamano que su
  texto pide, para que un contenedor le haga sitio.
- El minimo es un **suelo, no un tope**: `set_size()` y los anchors siguen
  mandando sobre el tamano real.

### Button

`Label` mas clic de raton. Cuatro estados, cada uno con su `StyleBox` y su color
de texto, con esta precedencia:

```
Disabled > Pressed > Hover > Normal
```

```cpp
NodeRef<Button> ok = panel->add_child<Button>("ok");
ok->set_text({"Aceptar"});
ok->get_stylebox(ButtonState::Normal).set_background_color("BLUE");
ok->get_stylebox(ButtonState::Hover).set_background_color("CYAN");
ok->get_stylebox(ButtonState::Pressed).set_background_color("GREEN");
ok->set_disabled(false);
ok->connect_signal("clicked", []{ SceneManager::get_instance().stop_running(); });
```

- `clicked` es una **senal**, no un callback: es la unica forma de decir que hace
  un boton, y admite varios oyentes.
- El minimo siempre cabe en el texto: un boton no puede quedar mas estrecho que
  su etiqueta. Como todo `Control`, eso es un suelo: `set_size()` y los anchors
  deciden el tamano real.
- `Pressed` significa boton izquierdo mantenido **sobre** el boton; `clicked`
  salta en el frame en el que se aprieta.
- Con foco, Enter y Space activan igual que un clic. `FocusMode` es `CLICK`
  por defecto: un clic le da el foco y Tab lo alcanza.
- Trampa: **`draw` solo pinta la caja del estado actual.** Si el `Normal` tiene
  marco y el `Hover` no, al pasar el raton por encima el marco desaparece (el
  texto se mantiene). Configura los estados que vayas a usar, o copia la caja.
  El texto, en cambio, si cae al `Normal` cuando el estado actual no tiene caja.

### PanelContainer

`Container` que dibuja un marco y estira al hijo dentro de el:

```cpp
NodeRef<PanelContainer> panel = root->add_child<PanelContainer>("panel", Vec2{1, 1});
panel->set_size({40, 12});
panel->get_stylebox().set_content_margin(1, 1, 1, 1);   // margen interior
```

Se espera un solo hijo: con varios, todos se estiran sobre la misma zona y se
pisan. Para mas, mete un `VBox`/`HBox` dentro.

### ScrollView

`PanelContainer` cuyo contenido se desplaza arrastrando un tirador:

```cpp
NodeRef<ScrollView> vista = root->add_child<ScrollView>("vista", Vec2{1, 1});
vista->set_size({30, 10});

NodeRef<VBox> lista = vista->add_child<VBox>("lista", Vec2{0, 0});
lista->set_anchor_preset(AnchorPreset::FullRect);   // el hijo tiene que rellenar
for (int i = 0; i < 40; ++i) {
    NodeRef<Label> linea = lista->add_child<Label>("linea" + std::to_string(i));
    linea->set_text({"linea " + std::to_string(i)});
    linea->set_fit_content(true);                   // sin esto no reserva alto
}
```

Tres cosas propias:

1. **El minimo ignora el contenido.** Es lo contrario que `PanelContainer`, y es
   deliberado: una vista dimensionada por su contenido nunca tendria nada que
   desplazar. El minimo es solo el marco mas la columna del tirador; el alto lo
   decide `set_size()`, los anchors o el padre.
2. **El tirador va fuera del marco.** La columna queda a la derecha del rect, no
   dentro, y se reserva como el borde: sumada al marco.
3. **El hijo tiene que rellenar y el contenido tiene que medir.** Sin
   `FullRect`/`Grow::Both` el hijo se queda en su esquina, y sin
   `fit_content(true)` los `Label` no aportan alto, asi que no hay nada que
   desplazar por mucho texto que tengan.

La barra solo se dibuja cuando el contenido es mas alto que la vista. La API:
`set_scroll_offset({0,10})`, `scroll_by({0,3})`, `scroll_to_top()`,
`scroll_to_bottom()`. La rueda tambien desplaza (ver seccion 7).

### ProgressBar

```cpp
NodeRef<ProgressBar> barra = panel->add_child<ProgressBar>("barra");
barra->set_range(0, 100);
barra->set_value(40);
barra->set_show_percentage(true);
```

`value` se acota al rango; un rango degenerado (`max <= min`) dibuja la barra
vacia. `value_changed(double)` solo salta cuando el valor efectivo cambia. Con
`set_indeterminate(true)` ignora el valor y pasea un bloque del 25% del ancho.

### Spinner

```cpp
NodeRef<Spinner> spinner = panel->add_child<Spinner>("spinner");
```

Avanza un frame cada `interval` (0.1 s por defecto) y, parado, sigue mostrando
el actual. Con `frames` vacio no dibuja nada.

### CheckBox

```cpp
NodeRef<CheckBox> aceptar = panel->add_child<CheckBox>("aceptar");
aceptar->set_text("Aceptar");
aceptar->connect_signal<bool>("toggled", [](bool activo) { /* ... */ });
```

`[x] texto` / `[ ] texto`: el indicador son tres columnas y el espacio antes
del texto solo aparece si hay texto. Un clic o Space/Enter con foco alternan.
`toggled(bool)` solo salta al cambiar.

### Timer

```cpp
NodeRef<Timer> timer = panel->add_child<Timer>("timer");
timer->set_wait_time(0.5);
timer->set_one_shot(true);
timer->connect_signal<>("timeout", [] { /* ... */ });
timer->start();
```

No se dibuja: es un `Node`, no un `Control`. Emite `timeout()` al cumplir el
periodo; en one-shot se para y en repetitivo sigue. `start()` reinicia el
periodo pero no `get_ticks()`.

### SpinBox

```cpp
NodeRef<SpinBox> precio = panel->add_child<SpinBox>("precio");
precio->set_range(0, 1000);
precio->set_decimals(2);
precio->set_step(0.5);
precio->set_value(9.99);
```

Hereda la edicion de `LineEdit` y reserva las dos columnas derechas para las
flechas. Mientras escribes, un numero completo actualiza el valor en vivo;
Enter o perder el foco lo acotan y lo reescriben con los decimales
configurados. Arriba/Abajo, PageUp/PageDown y el clic en la franja de flechas
mueven el valor. Con `max <= min` queda en lectura, fijado al minimo.

### SplitContainer

```cpp
NodeRef<SplitContainer> split = panel->add_child<SplitContainer>("split");
split->set_anchor_preset(AnchorPreset::FullRect);
split->set_min_first(10);
split->set_min_second(10);
split->get_divider_stylebox().set_background_color("BLUE");
```

Dos paneles con divisor arrastrable. `set_split_ratio(0..1)` reparte el espacio
**libre** (total menos minimos y divisor), asi que los minimos se respetan y el
ratio se conserva al redimensionar. El divisor se dibuja solo con su
`StyleBox`; por defecto esta vacio, invisible pero agarrable. Arrastrarlo usa
captura de raton; con foco, las flechas mueven una celda.

## 5. Aspecto: StyleBox y colores

`Label`, `Button` (uno por estado), `PanelContainer` y `ScrollView` (marco,
pista y tirador) tienen un `StyleBox`, accesible con `get_stylebox()`. Un
`StyleBox` es: color de fondo, borde, radio de esquina y margen de contenido.

```cpp
StyleBox& caja = panel->get_stylebox();
caja.set_background_color("WHITE");
caja.set_content_margin(1, 1, 1, 1);
```

### El borde necesita tres cosas, no dos

**Esta es la trampa mas comun del motor.** `has_border()` exige las tres a la
vez, y cualquiera que falte deja el borde sin dibujarse en silencio:

1. `set_border_style(StyleBorder::...)` distinto de `NONE`: es el valor por
   defecto, asi que si no lo pones, el borde no existe por muchas veces que
   pongas ancho y color.
2. `set_border_color(...)` con valor (`"BLACK"` o el indice `0`).
3. `set_border_width(n)` mayor que 0.

```cpp
panel->get_stylebox().set_border_style(StyleBorder::ROUNDED);  // 1. imprescindible
panel->get_stylebox().set_border_width(1);
panel->get_stylebox().set_border_color(Color::BLACK);
panel->get_stylebox().set_corner_radius(1);   // solo ROUNDED tiene esquinas curvas
```

Estilos disponibles: `ASCII` (`|` `-`), `DOUBLE`, `ROUNDED`, `HEAVY`, `DASHED`,
`NONE`. `corner_radius` solo afecta a `ROUNDED`; sin radio, `ROUNDED` degrada a
juntas rectas. `set_no_border()` deja el estilo a `NONE` y ademas borra el ancho
y el radio.

Un ancho de borde muy grande para una caja pequena se recorta, y una caja de una
sola celda en cualquier eje se queda sin borde: no hay interior que enmarcar.

### Si no dibujas nada, se ve blanco

`ConsoleRenderer` limpia el buffer a **blanco sobre blanco** (`fg = bg = 15`,
"BRIGHT_WHITE"). Un nodo sin `StyleBox` no pinta nada de su area, asi que se ve lo
que haya debajo: si nadie ha pintado ahi, es ese blanco. Consecuencia practica:
un panel sin fondo configurado, sobre un fondo sin pintar, es un bloque blanco.
Pon color de fondo a lo que quieras ver como panel.

### Los colores

16 colores de 4 bits, por nombre o por indice:

```cpp
label->set_text_color("CYAN");                  //por nombre
label->set_text_color(Color::from_name("CYAN")); //por nombre (lo mismo)
label->set_text_color(6);                       //por indice
```

| Indice | Nombre | Indice | Nombre |
|---|---|---|---|
| 0 | `BLACK` | 8 | `BRIGHT_BLACK` |
| 1 | `RED` | 9 | `BRIGHT_RED` |
| 2 | `GREEN` | 10 | `BRIGHT_GREEN` |
| 3 | `YELLOW` | 11 | `BRIGHT_YELLOW` |
| 4 | `BLUE` | 12 | `BRIGHT_BLUE` |
| 5 | `MAGENTA` | 13 | `BRIGHT_MAGENTA` |
| 6 | `CYAN` | 14 | `BRIGHT_CYAN` |
| 7 | `WHITE` | 15 | `BRIGHT_WHITE` |

Trampa silenciosa: `Color::from_name()` distingue mayusculas y minusculas, y
cualquier nombre que no reconoce devuelve 7 (blanco). `"blue"` en minuscula es
blanco, no azul.

### El margen de contenido

`set_content_margin(left, top, right, bottom)` es el hueco entre el borde de la
caja y su contenido, y **cuenta para el minimo** del nodo: un panel estrujado por
debajo de sus margenes pierde contenido, no el marco.

### Tema centralizado

`Theme` guarda `StyleBox` y colores por clave. La instancia por defecto esta
vacia y **no se aplica sola**:

```cpp
Theme& tema = Theme::get_default();

StyleBox panel;
panel.set_background_color("BLUE");
tema.set_style("panel", panel);
tema.set_color("text.primary", Color::from_name("WHITE"));

apply_theme(*escena, tema);
```

Cada control lee sus claves en `apply_theme()`; lo que el tema no trae se queda
como estaba. `set_stylebox()` manual manda hasta el siguiente `apply_theme()`.
Claves principales: `panel`, `button.normal/hover/pressed/disabled`,
`line_edit`, `list_view`, `progress_bar`, `check_box`, `spin_box`,
`split_container`, `text.primary/secondary/disabled`,
`selection.background/text`; extensiones: `label`, `spinner`,
`progress_bar.fill/background/text`, `split_container.divider`.

## 6. Logica propia: Script

Un `Script` cuelga comportamiento de un nodo existente sin derivar de su clase
C++. Se deriva de `Script<N>` (o `Script<Node>`), donde `node` es el puntero ya
tipado:

```cpp
class Contador : public Script<Node> {
public:
    int clicks = 0;

    void on_attached() override {
        // "clicked" lo declara Button en su constructor
        connect_script_signal("clicked", node, this, &Contador::al_clicar);
    }

    void al_clicar() { ++clicks; }

    void on_process(double dt) override {
        if (clicks > 3) SceneManager::get_instance().stop_running();
    }
};

// sobre un nodo que ya tienes:
NodeRef<Button> ok = fila->add_child<Button>("ok", Vec2{0, 0});
ok->attach_script<Contador>();
ScriptRef<Node, Contador> c = ok->get_script_as<Contador>();
if (c.is_valid()) c.script()->clicks = 3;
```

Hooks:

| Hook | Cuando salta |
|---|---|
| `on_attached` | al ligar el script al nodo |
| `on_detached` | desde el destructor del nodo, lo ultimo que ve tu script |
| `on_enter_tree` / `on_exit_tree` | solo al entrar o salir del arbol de escena |
| `on_process(dt)` | cada frame, con el nodo en el arbol |

- **Un solo script por nodo, y no se sustituye.** Monta el subarbol y adjunta
  los scripts antes de entregar el nodo a la escena.
- `attach_script<T>(args...)` reenvia los argumentos al constructor de `T`: es la
  via para pasarle referencias a otros nodos.
- Un script **no dibuja**. Para dibujado propio, deriva el nodo y sobrescribe
  `draw()`.
- Los callbacks solo son seguros si respetas el orden de la base (seccion 1) y si
  no liberas cosas desde `on_detached` (es lo ultimo que ocurre).

### Senales

El emisor nombra un evento, el oyente se conecta al nombre:

```cpp
// dentro de un script:
declare_signal<int>("vida_cambiada");
emit_signal("vida_cambiada", vida);

// oyente, desde otro nodo:
emisor->connect_signal<int>("vida_cambiada", [this](int v){ barra = v; });
emisor->connect_script_signal("vida_cambiada", this, &MiScript::al_cambiar);
```

- Las **firmas se comprueban al conectar**, no al emitir: un reactor con los
  parametros distintos es error de compilacion. `emit_signal("s", d)` declara
  `void(int)`: los argumentos se degradan (se quitan referencias y `const`), pero
  no se convierten enteros.
- El dueno de una conexion es **el nodo del reactor**, no el del emisor. Cuando
  ese nodo se destruye, la conexion se descarta sola en el siguiente `emit`. Las
  formas de miembro leen el dueno del script, asi que no hay que desconectar
  nada a mano. Una conexion sin dueno (un lambda sobre `Signal::connect`
  directo, o el bus sin nodo) **no** se descarta sola: es tu
  `disconnect_signal(id)`.
- `emit` recorre una copia de la lista: un reactor puede conectar,
  desconectar o liberar nodos mientras corre. Un reactor `once` (segundo
  argumento de `connect`) se borra antes de llamarse.
- Consultas: `has_signal<int>("nombre")`, `is_connected(id)`,
  `disconnect_signal(id)`, `get_signal_count()`, `clear_signals()`.

### El bus global

Para lo que no es de un nodo:

```cpp
// dentro de un script:
bus().connect_script_signal("mouse_clicked", this, &MiScript::al_clicar);
```

El motor emite ademas, desde `Input::refresh_input()`:

| Senal | Carga | Cuando |
|---|---|---|
| `mouse_clicked` | `(int boton, Vec2 pos)` | 1 = izquierdo, 2 = derecho; como maximo una por frame |
| `mouse_moved` | `(Vec2 pos)` | solo si la posicion cambio, y **tampoco en el primer frame** |
| `input` | `(const InputEvent&)` | cada evento, antes del recorrido del arbol |
| `unhandled_input` | `(const InputEvent&)` | lo que el recorrido dejo sin consumir |

El bus no se limpia al cambiar de escena: llama a
`SignalBus::get_instance().clear()` donde signifique algo.

## 7. Entrada

- `Input::mouse_pos` (`Vec2`), `Input::l_click`, `Input::r_click`,
  `Input::l_click_just_pressed`, `Input::r_click_just_pressed`. Se refrescan al
  principio del frame.
- **Hay teclado y foco.** `IOSTerminal::take_input_events()` entrega
  `InputEvent` de tecla, raton y rueda, y el frame los enruta por el arbol.
  `Control::on_gui_input` recibe teclas solo si el control tiene el foco
  (`FocusMode::CLICK`/`ALL`, `grab_focus()`, y Tab via `focus_next()`).
- **Hay rueda.** Un `InputEvent::MOUSE_WHEEL` trae `wheel_delta`; el
  `ScrollView` la usa. Un control propio la lee en `on_gui_input` como cualquier
  otro evento de raton.
- Para interaccion propia, la via corta son las senales del bus; la via de
  siempre es `on_gui_input()` para la accion y `on_update()` +
  `is_inside(Input::mouse_pos)` solo para hover. No hagas las dos para el mismo
  clic: el evento ya se consume al enrutarse.

## 8. Dibujar a medida

`ConsoleRenderer` expone cuatro primitivas y recorta contra el `clip` que se le
pasa:

```cpp
class MiNodoDibujante : public Label {
public:
    MiNodoDibujante(std::string n, Vec2 p) : Label(std::move(n), p) {}

    void on_draw(ConsoleRenderer& renderer, const Rect& clip) override {
        renderer.draw_box(get_rect(), StyleBorder::DASHED, Color::from_name("CYAN"),
                          0, 1, 0, clip);
        Label::on_draw(renderer, clip);   // siempre la base al final
    }
};
```

| Primitiva | Para que |
|---|---|
| `fill_rect(area, ch, fg, bg, clip)` | pintar un bloque con un caracter |
| `put_text(pos, lineas, fg, bg, clip)` | texto multilinea ya envuelto |
| `draw_box(area, estilo, fg, bg, ancho, radio, clip)` | un marco |
| `put_char(pos, ch, fg, bg, clip)` | una celda suelta |

`ch` es un `wchar_t`: `L' '`, `L'#'`, `L'\u2593'`. Un clip vacio no dibuja nada.
El `get_rect()` de un `Control` es su rect global **del ultimo layout**, que es
tambien con el que se dibuja.

## 9. Recetas completas

### Un dialogo con marco y botones

```cpp
class Dialogo : public Script<Node> {
public:
    void on_attached() override {
        connect_script_signal("clicked", node->get_node<Button>("panel/columna/ok").get(),
                              this, &Dialogo::aceptar);
    }
    void aceptar() { SceneManager::get_instance().stop_running(); }
};

std::unique_ptr<Node> crearEscena() {
    auto root = std::make_unique<Node>("root");

    NodeRef<Control> caja = root->add_child<Control>("caja", Vec2{0, 0});
    caja->set_anchor_preset(AnchorPreset::FullRect);
    caja->set_clip_children(true);

    NodeRef<PanelContainer> panel = caja->add_child<PanelContainer>("panel", Vec2{3, 2});
    panel->set_size({44, 12});
    panel->get_stylebox().set_border_style(StyleBorder::ROUNDED);  // sin esto no hay borde
    panel->get_stylebox().set_border_width(1);
    panel->get_stylebox().set_border_color(Color::BLACK);
    panel->get_stylebox().set_corner_radius(1);
    panel->get_stylebox().set_background_color("WHITE");
    panel->get_stylebox().set_content_margin(1, 1, 1, 1);
    panel->attach_script<Dialogo>();

    NodeRef<VBox> columna = panel->add_child<VBox>("columna", Vec2{0, 0});
    columna->set_anchor_preset(AnchorPreset::FullRect);
    columna->set_separation(1);
    columna->set_content_alignment(ContentAlignment::Begin);

    NodeRef<Label> pregunta = columna->add_child<Label>("pregunta");
    pregunta->set_text({"Guardar los cambios antes de salir?"});
    pregunta->set_fit_content(true);
    pregunta->set_text_color("BLACK");

    NodeRef<HBox> botones = columna->add_child<HBox>("botones", Vec2{0, 0});
    botones->set_separation(2);
    botones->set_anchor_preset(AnchorPreset::FullRect);

    NodeRef<Button> ok = botones->add_child<Button>("ok");
    ok->set_text({"Guardar"});
    ok->set_anchor_preset(AnchorPreset::TopLeft);
    ok->get_stylebox(ButtonState::Normal).set_background_color("GREEN");
    ok->get_stylebox(ButtonState::Hover).set_background_color("BRIGHT_GREEN");

    NodeRef<Button> no = botones->add_child<Button>("no");
    no->set_text({"Salir"});
    no->set_anchor_preset(AnchorPreset::TopLeft);
    no->get_stylebox(ButtonState::Normal).set_background_color("RED");
    no->get_stylebox(ButtonState::Hover).set_background_color("BRIGHT_RED");
    no->connect_signal("clicked", []{ SceneManager::get_instance().stop_running(); });

    return root;
}

int main() {
    SceneManager::get_instance().change_scene(crearEscena());
    SceneManager::get_instance().start_running();
    return 0;
}
```

Notas de la receta:

- El `HBox` mide sus celdas por el minimo de cada hijo, y un `Button` siempre
  cabe en su texto, asi que la fila sale del tamano justo sin calcular nada.
- `connect_script_signal` se conecta en `on_attached`, que es cuando el subarbol
  ya esta montado. Se puede conectar por ruta, sin guardar el `NodeRef` al boton.
- `set_anchor_preset(AnchorPreset::TopLeft)` en cada boton: dentro de un `HBox`
  el hijo ancla a su esquina y se queda con el tamano que pide.

### Cambiar de escena

```cpp
SceneManager::get_instance().change_scene(crearMenu());   // en cualquier momento
```

El cambio se aplica al principio del frame siguiente: el nodo viejo hace
`exit_tree()` y el nuevo `enter_tree()`. `change_scene(nullptr)` deja la escena
vacia; `take_scene()` te devuelve la raiz actual como `unique_ptr`.

## 10. Tabla de trampas

| Sintoma | Causa | Arreglo |
|---|---|---|
| El borde no se ve | `border_style` sigue en `NONE` | `set_border_style(StyleBorder::...)` |
| El borde es blanco cuando pedi otro color | nombre en minuscula o desconocido | nombres en MAYUSCULAS; `Color::from_name` devuelve 7 si no conoce el nombre |
| El panel se ve como un bloque blanco | no hay color de fondo: el buffer arranca en blanco sobre blanco | `set_background_color(...)` |
| El `Label` no reserva sitio en el `HBox` | sin `fit_content` no tiene minimo propio | `set_fit_content(true)` |
| El texto del `Label` se corta | alto insuficiente; la vertical se recorta en el propio nodo | mas alto, o un ancestro con `clip_children` |
| El hijo del `PanelContainer` no ocupa el panel | el hijo ancla a su esquina por defecto | `set_anchor_preset(AnchorPreset::FullRect)` |
| La posicion que le puse a un hijo se pierde | el contenedor es dueno de la posicion de sus hijos y la reescribe cada frame | muevelo dentro de su celda, o usa anchors y `Grow` |
| El scroll no se mueve | el `VBox` hijo no rellena, o los `Label` no miden | `FullRect` en el hijo + `fit_content(true)` en los `Label` |
| El boton no responde nunca | el nodo esta oculto o fuera del arbol | comprueba `is_visible_in_tree()` y `is_in_tree()` |
| El marco del boton desaparece al pasar el raton | `on_draw` solo pinta la caja del estado actual | configura los estados que uses, o copia la caja `Normal` |
| El nodo no se destruye | `free()`/`queue_free()` fuera del bucle | llama dentro de `on_update`, un callback o un script |
| El reactor se sigue llamando con el objeto destruido | conexion con dueno puesto en el emisor | formas de miembro (`connect_script_signal`): el dueno es el oyente |
| El programa no sale | nadie llama a `stop_running()` | conecta la senal del boton de salir, o `stop_running()` en un `on_process` |
| La rueda no hace nada | el evento no llega al control | el `ScrollView` la usa; si es un control propio, lee `MOUSE_WHEEL` en `on_gui_input` |
| Mi subclase ya no compila: `update` no es virtual | las fases del frame pasaron a wrappers no virtuales | sobrescribe `on_update`, `on_update_layout`, `on_route_input`, `on_route_unhandled_input` u `on_draw` |
| Un nodo oculto sigue dibujandose | se llama al hook `on_draw` en vez de al wrapper `draw` | llama siempre a `draw()`; los hooks son para sobrescribir, no para invocar |
| La captura no recibe el movimiento fuera del rect | se enruta a mano sin pasar por la captura | llama a `Control::route_captured_input(events)` antes de `route_input`, o usa `run_frame` |
| Una llamada diferida usa un nodo muerto | capturo un `Node*` crudo | captura un `NodeRef` y comprueba `if (ref)` dentro |
| El rect de un nodo oculto es `{0,0}` | ocultar invalida la cache a proposito | no lo uses para hit-testing; al mostrarlo, el siguiente layout lo recalcula |
| Cambio el `Theme` y no se ve nada | el tema no se aplica solo | llama a `apply_theme(root, theme)` cuando toque |
| Mi `StyleBox` manual desaparece | `apply_theme()` lo pisa | vuelve a aplicarlo despues del tema, o no llames a `apply_theme` |
| El divisor del `SplitContainer` no se ve | su `StyleBox` esta vacio por defecto | `get_divider_stylebox().set_background_color(...)`; sigue siendo agarrable sin estilo |
| El `SpinBox` no deja escribir | el rango es degenerado (`max <= min`) | dale un rango valido; en lectura se queda fijado al minimo |
