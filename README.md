# GuayabaArduinoTUI

TUI en C++17 para navegar tus sketches, editarlos, compilarlos, cargarlos en un
Arduino y ver el monitor serie, sin salir de la terminal. Usa cuatro pestanas
(`Sketch`, `Placa`, `Monitor`, `Problemas`), overlays modales del motor y un tema
fijo "terminal moderno" con fondo oscuro y acentos cian/verde.

Construida sobre [GuayabaTUIEngine](https://github.com/CebGIN/GuayabaTUIEngine),
incluido como submodulo en `third_party/GuayabaTUIEngine` y fijado al tag
`v1.4.0-alpha` (ver [Submodulo](#submodulo)).

```
 Guayaba Arduino TUI  ·  ~/sketches
 Puerto: /dev/ttyUSB0  ·  Placa: Arduino Nano  ·  FQBN: arduino:avr:nano (auto)
 1 Sketch  2 Placa  3 Monitor  4 Problemas
 ╭────────────────────────────────────────────────────────────────────────╮
 │ SKETCHES                          ACTIVIDAD Y LOG                      │
 │  Buscar sketch...                 listo · Practica1/Practica1.ino      │
 │ ╭─────────────────────────────────╮ ╭──────────────────────────────────╮ │
 │ │ ├─ ▾ Practicas                  │ │ [12:00:00] [info] raiz: ...      │ │
 │ │ │  └─   Practica1.ino           │ │ [12:00:04] [ok] Compilacion...   │ │
 │ │ │                                 │ ╰──────────────────────────────────╯ │
 │ │                                 │ SALIDA DEL JOB                       │
 │ │                                 │ Sketch uses 924 bytes...             │
 │ ╰─────────────────────────────────╯                                        │
 ╰────────────────────────────────────────────────────────────────────────╯
  Compilar    Subir    Cancelar    Salir
 listo | Practica1/Practica1.ino | 1-4 pestanas · Tab foco · F1/? ayuda · q salir
```

## Que hace

- **Pestanas** (`TabContainer` del motor): `1 Sketch`, `2 Placa`, `3 Monitor` y
  `4 Problemas`. Cabecera global (titulo, puerto/placa/FQBN activos y estado del
  job) y pie global (acciones y barra de estado/ayuda) siempre visibles fuera de
  las pestanas. El job, el escaneo de puertos, el monitor y el catalogo siguen
  vivos en segundo plano aunque cambies de pestana.
- **Tema unico fijo "terminal moderno"**: paleta ANSI de fondo oscuro, acentos
  cian/verde, bordes redondeados limpios, botones compactos y seleccion
  invertida (cian/negro). Se construye un `guayaba::Theme` fijo y se aplica de
  forma explicita con `apply_theme` a la escena y a cada overlay; no hay cambio
  de tema en runtime.
- **Arbol de sketches** (pestana 1): expandir, colapsar, filtrar por nombre y
  refrescar sin perder el estado. Incluye el registro de actividad con marcas de
  tiempo, la salida del ultimo job y el estado del sketch seleccionado.
- **Editor externo**: `e` suspende la TUI y abre el archivo en `$VISUAL` /
  `$EDITOR` (o `nano`). Al volver, refresca el arbol.
- **Compilacion y subida** con `arduino-cli` en un hilo aparte; la interfaz
  sigue respondiendo y el log se ve en vivo.
- **Placa y puerto** (pestana 2): puerto, VID/PID, serial, placa detectada, FQBN
  resuelto, acceso/permisos y errores de escaneo; boton para reabrir el picker de
  puerto, boton `Guardar placa (F4)` y catalogo de placas con busqueda por
  nombre/FQBN (presets AVR + `arduino-cli board listall` en segundo plano + cache
  de 24 h).
- **Perfiles de placa ("Mis placas")**: guarda la placa actual con un alias
  (`F4`), su FQBN y sus identificadores USB estables (VID/PID, serial y ruta
  `by-path`); no ata el perfil a `/dev/ttyUSB*`. Si la placa aun no tiene FQBN
  resuelto, `F4` abre primero el selector de modelo y despues pide el alias. En
  la pestana Placa aparecen en
  la lista `MIS PLACAS` con su modelo y estado (`/dev/ttyUSB0`, `ausente` o
  `ambigua (N)`). `Enter` aplica un perfil y resuelve el puerto por identidad
  aunque la placa cambie de conector; `F6` renombra el alias y `Supr` elimina el
  perfil con confirmacion. Los perfiles tambien aparecen primero en el selector
  de FQBN cuando la placa es desconocida. Si hay dos placas identicas sin serial
  unico se abre el picker filtrado con los candidatos; si no aparece ninguna se
  conserva el FQBN y se pedira puerto al subir. Se persisten en
  `~/.config/guayaba-arduino-tui/perfiles.ini`.
- **Picker de puerto al arrancar**: si `port` es `auto` (o vacio) y no hay
  puerto elegido en la sesion, se abre siempre el overlay modal, incluso con una
  sola placa. Con 0 puertos muestra un mensaje claro y permite reescanear o
  continuar sin placa. `--port DEV` explicito evita el picker. La eleccion vive
  en `SessionSelection` y no se guarda sola en `config.ini`.
- **FQBN automatico y modal al compilar**: con `fqbn = auto` se usa el FQBN
  elegido en la sesion (perfil guardado, catalogo o picker) o, si no hay, el de
  la placa detectada; si la placa es desconocida, al compilar/subir se abre un
  overlay modal con tus perfiles guardados primero, busqueda en el catalogo,
  presets y FQBN personalizado. Al elegir se recuerda en la sesion, se llama a
  `set_fqbn()` y se reanuda la accion pendiente (compilar, subir o
  subir+monitor).
- **Monitor serie** (pestana 3): vista con scroll al final, estado
  abierto/cerrado, puerto y baudios; abrir/cerrar; baudios de la lista ampliada
  (hasta 921600) y personalizados (1..4000000) con reinicio automatico si el
  monitor estaba abierto; envio con fin de linea `None`/`CR`/`LF`/`CRLF`,
  limpieza del campo y error claro si el puerto no esta abierto; timestamps
  `[HH:MM:SS.mmm]`; pausa/reanudar sin perder la cola (tope 1000 lineas); limpiar.
- **Problemas y metricas** (pestana 4): diagnosticos del ultimo build
  (error/warning/note con archivo:linea y apertura en el editor en esa linea),
  memoria FLASH/RAM con porcentajes, barras y delta contra el build anterior del
  mismo sketch, duracion del ultimo build y estado del job.
- **Configuracion desde la UI** (`F2`): overlay modal con puerto, FQBN, baudios,
  editor, campana, profundidad del arbol y archivos ocultos. Guardado atomico en
  el INI; no persiste selecciones de sesion no confirmadas.
- **Acciones de archivo** (`a`): editar, nuevo sketch desde plantilla, duplicar,
  renombrar y borrar con confirmacion. **Busqueda global** (`g`): texto en todos
  los `.ino/.cpp/.h/.md...`, con salto a la linea.
- Los `.cpp` sueltos se convierten en un sketch valido en la cache: el archivo
  original no se toca. Asi puedes cargar `Practica1.cpp` sin renombrarlo.

## Requisitos

- Linux (el motor tambien soporta Windows, pero esta app usa termios para el
  monitor serie y solo compila en Linux).
- CMake >= 3.14 y un compilador C++17.
- `arduino-cli` con el core instalado, por ejemplo:

  ```bash
  arduino-cli core list
  # arduino:avr  1.8.6
  ```

- Un editor de terminal (`nano`, `vim`, `micro`...). Para editores graficos
  usa la variante que espera, por ejemplo `editor = code --wait`.
- Tu usuario en el grupo `dialout` para abrir `/dev/ttyUSB*`:

  ```bash
  sudo usermod -aG dialout $USER   # cerrar sesion y volver a entrar
  ```

## Compilar y ejecutar

```bash
cmake -S . -B build
cmake --build build -j

# arranca en la carpeta actual (la raiz del arbol)
cd ~/Documentos/Code/URU/Micro/Arduino
~/Documentos/Code/GuayabaArduinoTUI/build/guayaba-arduino-tui
```

Opciones:

```
--root DIR            raiz del arbol (por defecto: el directorio actual)
--port DEV            puerto serie, o 'auto'
--fqbn FQBN           objetivo de arduino-cli, o 'auto' (por defecto: auto)
--baud N              baudios del monitor (9600 por defecto)
--arduino-cli RUTA    binario de arduino-cli
--editor COMANDO      editor externo; pisa $VISUAL/$EDITOR
--bell errors|off     campana al fallar (errors por defecto)
--max-depth N         profundidad del arbol (4 por defecto)
--show-hidden         incluye archivos ocultos
--config ARCHIVO      INI de configuracion
-h, --help
--version
```

Por defecto el FQBN es `auto`: se resuelve con la placa que detecte
`arduino-cli`. Si la placa aparece como desconocida, la app pide el FQBN al
compilar. Para fijar una placa concreta usa `--fqbn` (por ejemplo
`--fqbn arduino:avr:nano:cpu=atmega328old` para un Nano con bootloader viejo o
`--fqbn arduino:avr:nano` para uno nuevo). Un `--port DEV` explicito tambien
evita el picker de arranque.

## Interfaz, pestanas y overlays

- La cabecera muestra el estado del job (`listo`, `compilando`, `ok`, `error`...)
  y el puerto/placa/FQBN activos.
- El `TabContainer` del motor muestra solo la pestana activa; las demas siguen
  conservando su estado y sus procesos (job, escaneo, monitor, catalogo) corren
  en `AppController`/servicios aunque la pestana este oculta.
- El pie mantiene siempre los botones `Compilar`, `Subir`, `Cancelar` y `Salir`
  (tambien clicables) y la barra de estado con el sketch seleccionado y la ayuda
  de teclas.
- Todos los dialogos (ayuda, busqueda, nuevo sketch, edicion de texto,
  confirmacion, acciones, ajustes, picker de puerto, selector de FQBN y selector
  de baudios) son overlays modales de `SceneManager::push_overlay()`: se dibujan
  por encima de pestanas y cabecera, reciben la entrada primero, se cierran con
  `pop_overlay()`/Escape y restauran el foco al cerrarse. Los overlays usan el
  mismo tema fijo y un script de teclado propio para `Tab` (el `FocusManager`
  del motor recorre la escena, no la pila de overlays).
- Orden de resolucion del FQBN: `fqbn` explicito en config/`--fqbn` >
  eleccion explicita de la sesion (perfil guardado, catalogo o picker) > placa
  detectada por `arduino-cli` > selector modal al compilar. Si el FQBN es
  explicito en config, la pestana Placa lo indica y recuerda que
  `F2 > FQBN: auto` vuelve a modo automatico.
- El puerto activo para subir y para el monitor es el elegido en la sesion (o el
  explicito de config/`--port`), nunca uno obsoleto. Con un perfil activo, antes
  de subir o abrir el monitor se vuelve a resolver su puerto por VID/PID, serial
  o ruta USB, de modo que puedes cambiar la placa de conector sin tocar nada.

## Teclas

| Tecla | Accion |
|---|---|
| `1` `2` `3` `4` | ir directamente a Sketch, Placa, Monitor o Problemas |
| `↑` `↓` | mover el cursor por el arbol/listas |
| `→` / `←` | en el arbol: expandir/colapsar o subir al padre; en la barra de pestanas con foco: cambiar pestana |
| `Enter` / doble clic | abrir/cerrar carpeta; elegir archivo, placa, puerto o baudio; abrir problema |
| `e` | editar el archivo seleccionado |
| `c` | compilar (abre el selector de FQBN si la placa es desconocida) |
| `u` | compilar y subir |
| `s` | compilar, subir y abrir el monitor |
| `m` | abrir/cerrar el monitor serie (al abrir pasa a la pestana Monitor) |
| `p` | abrir la pestana Problemas y enfocar la lista si hay diagnosticos |
| `Tab` | mover el foco entre controles (en overlays, solo dentro del overlay) |
| `n` | nuevo sketch desde plantilla |
| `a` | menu de acciones de archivo |
| `g` | busqueda global |
| `F2` | ajustes: puerto, FQBN, baudios, editor, campana, profundidad, ocultos |
| `F4` | guardar la placa actual como perfil con alias (pide o confirma alias) |
| `F6` | en la pestana Placa: renombrar el perfil seleccionado |
| `Supr` | en la pestana Placa: eliminar el perfil seleccionado (con confirmacion) |
| `F1` o `?` | ayuda |
| `/` | ir a la pestana Sketch y enfocar el filtro |
| `r` | reescanear el arbol (en el picker de puerto: reescanear puertos) |
| `Esc` | cerrar overlay/filtro; en overlays modales cancela la accion pendiente |
| `q` | salir |

Los atajos de letra y numeros no se disparan mientras escribes en un campo de
texto (filtro, busqueda, nombre, FQBN personalizado, envio del monitor) ni con
un overlay modal abierto. Dentro de un overlay, `Tab` cicla el foco
solo entre sus controles, `Enter` confirma y `Esc` cierra. Las teclas `1`-`4`
seleccionan pestana cuando ningun `LineEdit` esta consumiendo texto.

## Configuracion

Archivo por defecto: `~/.config/guayaba-arduino-tui/config.ini`.

```ini
# ruta raiz; vacio o ausente = directorio actual
root = /home/cebrian/Documentos/Code/URU/Micro/Arduino

# 'auto' abre el picker de puerto al arrancar
port = auto

# 'auto' resuelve con la placa detectada (o pide FQBN al compilar)
fqbn = auto
arduino_cli = arduino-cli
baud = 9600
max_depth = 4
show_hidden = false

# vacio = $VISUAL / $EDITOR / nano
editor = nano

# errors = campana al fallar; off = silencio
bell = errors
```

`F2` abre el overlay de ajustes y guarda de forma atomica en el INI (archivo
temporal + rename). Las elecciones hechas en el picker de puerto, el selector de
FQBN, el catalogo de Placa y el baud seleccionado en Monitor son de sesion: no
se escriben en `config.ini` hasta que las confirmas explicitamente desde `F2`.
`F2` no cambia `root` ni `arduino_cli`. Los flags de la linea de comandos siguen
teniendo prioridad en el siguiente arranque; la TUI lo recuerda en el log.

## Perfiles de placas (`perfiles.ini`)

Archivo por defecto: `~/.config/guayaba-arduino-tui/perfiles.ini` (bajo
`$XDG_CONFIG_HOME` si esta definido). Se guarda de forma atomica y es editable a
mano:

```ini
[perfil "nano-azul"]
fqbn = arduino:avr:nano:cpu=atmega328old
nombre = Arduino Nano
vid = 1a86
pid = 7523
serial = SN-NANO-1
by_path = pci-0000:00:14.0-usb-0:4:1.0-port0
```

- El alias es unico sin distinguir mayusculas; no puede contener comillas,
  corchetes, `=` ni caracteres de control. El FQBN es obligatorio.
- `vid`, `pid`, `serial` y `by_path` son la identidad de la placa. `by_path` se
  rellena leyendo `/dev/serial/by-path` y solo se usa como desempate.
- Al aplicar un perfil: primero se busca coincidencia de serial + VID/PID; si no,
  VID/PID (sin aceptar puertos con otro serial distinto); si hay varias, se
  desempata por `by_path`; si sigue habiendo varias se abre el picker filtrado;
  si no hay ninguna se conserva el FQBN y se pedira puerto al subir o abrir el
  monitor. Las placas CH340 sin serial unico pueden resultar ambiguas si hay
  varias conectadas a la vez.
- Si `fqbn` o `port` estan fijados explicitamente en `config.ini`/CLI, siguen
  teniendo prioridad y la app lo avisa en ACTIVIDAD.

## Monitor serie

La pestana Monitor muestra estado abierto/cerrado, puerto y baudios actuales, la
vista de lineas con scroll al final y los controles:

- **Abrir/Cerrar monitor** (`m` o boton). Al abrir se reinicia la placa (DTR).
- **Baud**: boton que abre un overlay con la lista ampliada
  (`300..921600`) y un campo para baudios personalizados; valida `1..4000000`.
  Si cambias el baud con el monitor abierto, se reinicia con el nuevo valor.
- **Timestamps on/off**: las lineas nuevas se prefijan con
  `[HH:MM:SS.mmm]`.
- **Pausa/Reanudar**: en pausa `take_lines()` queda vacio y las lineas recibidas
  se siguen acumulando en la cola acotada (1000); al reanudar se drenan sin
  perder lo encolado.
- **Limpiar**: vacia la cola del monitor y la vista.
- **Enviar** con selector de fin de linea `None`/`CR`/`LF`/`CRLF`: si el puerto
  no esta abierto muestra un error claro; tras enviar limpia el campo.

El drenado corre en `AppController::on_process` aunque estes en otra pestana.

## Problemas y metricas

`arduino-cli` compila una copia en la cache, asi que los errores apuntan a
`~/.cache/guayaba-arduino-tui/sketches/...`. La app traduce:

- el `.ino` principal de la copia -> tu `.cpp` o `.ino` original;
- las cabeceras copiadas -> la cabecera de tu carpeta;
- los errores de librerias -> la ruta absoluta real.

En la pestana `4 Problemas`, `Enter` sobre un diagnostico abre el editor en esa
linea. Si el editor no entiende `+N`, se abre el archivo y la linea queda
anotada en ACTIVIDAD. Si el build falla con diagnosticos, la UI abre la pestana
Problemas y enfoca la lista.

Al terminar cada job se registra `BuildMetrics` en `BuildMetricsTracker` usando
como clave la ruta del sketch y la duracion medida desde que arranca hasta que
termina el job. La pestana muestra FLASH/RAM con barras, bytes, porcentaje y
delta (`+N B` / `-N B` / `0 B` / `sin referencia`) contra el build anterior del
mismo sketch, ademas de la duracion y el estado (`OK`, `ERROR`, `CANCELADO`).

## Cache de sketches

Cada compilacion copia el archivo elegido (y sus cabeceras) a:

```
~/.cache/guayaba-arduino-tui/sketches/<nombre>-<hash>/<nombre>/
```

Para un `.cpp`, el destino es `<nombre>/<nombre>.ino` (la carpeta y el archivo
deben llamarse igual, lo exige arduino-cli); para un `.ino`, se copian tambien
las demas pestanas `.ino` y las cabeceras de la misma carpeta.

Tambien se copian los `.cpp`/`.c` hermanos que **no** definen `setup()`/`loop()`
(helpers). Si el `.ino` es un wrapper sin `setup()`/`loop()`, se copia el unico
`.cpp` hermano que los define como implementacion principal. Si seleccionas un
`.cpp` helper sin `setup()`/`loop()`, la app te pide que selecciones el principal
o el `.ino`. Nunca se escribe en tu carpeta de origen.

## Cache de placas

El catalogo para el selector de FQBN se guarda en
`~/.cache/guayaba-arduino-tui/boards.json` (o bajo `$XDG_CACHE_HOME`). Es un
JSON reducido con las placas de `arduino-cli board listall --format json`
(nombre, FQBN y plataforma) y se escribe de forma atomica. Se considera fresca
durante 24 h: dentro de ese plazo se usa sin ejecutar `arduino-cli`; caducada se
sigue mostrando mientras se refresca en segundo plano. Los presets AVR (Nano con
bootloader antiguo/nuevo, Uno y Mega 2560) siempre estan disponibles aunque falle
`arduino-cli` o no haya cache. El estado (cargando / cache / error) se ve en la
pestana Placa y en el selector modal de FQBN; la UI se refresca periodicamente
sin bloquear el frame.

## Pruebas

```bash
cmake -S . -B build-tests -DGUAYABA_ARDUINO_TUI_TESTS=ON
cmake --build build-tests -j
./build-tests/guayaba_arduino_tests
ctest --test-dir build-tests --output-on-failure
```

Los tests crean sus directorios temporales en `$TMPDIR` (o en el directorio
temporal del sistema si no esta definida); no hace falta preparar ninguna
carpeta.

Cubren el parser JSON, la configuracion y su guardado, la seleccion de
puerto/FQBN, el catalogo de placas y su cache, los perfiles de placa (INI
atomico, validaciones, resolucion de puerto por VID/PID/serial/by_path), el
arbol (orden, expansion, filtro), los procesos (timeout y cancelacion), el
monitor serie con un pty (incluido envio, pausa, timestamps y baudios), la
conversion de `.cpp` a sketch, el parser de errores, tamanos y metricas de
build, las acciones de archivo, la busqueda y la construccion del comando del
editor.

## Submodulo

El motor vive como submodulo de Git en `third_party/GuayabaTUIEngine`, fijado
al tag `v1.4.0-alpha` de
[GuayabaTUIEngine](https://github.com/CebGIN/GuayabaTUIEngine). Tras clonar el
repositorio o cambiar de rama que modifique el pin, inicializalo con:

```bash
git submodule update --init --recursive
```

Para actualizar el motor a otro tag o commit, cambia el pin dentro del
submodulo (`git -C third_party/GuayabaTUIEngine checkout <tag>`) y commitea el
nuevo gitlink junto con `.gitmodules`.

El `CMakeLists.txt` usa `add_subdirectory()` sobre esa ruta y, si no existe,
cae a `find_package(GuayabaTUIEngine 1.4)`.

## Limitaciones

- Una sola raiz por ejecucion.
- El editor es externo: la TUI no edita texto por si misma.
- No hay autocompletado ni resaltado de sintaxis.
- No administra librerias ni cores de Arduino.
- `F2` cambia puerto, FQBN, baudios, editor, campana, profundidad y archivos
  ocultos, pero no `root` ni `arduino_cli`.
- Los editores graficos necesitan `--wait` (por ejemplo `code --wait`); si no,
  la TUI vuelve antes de que guardes.
- El monitor serie y los procesos usan termios/fork: Linux solamente.
