# GuayabaArduinoTUI

TUI en C++17 para navegar tus sketches, editarlos, compilarlos, cargarlos en un
Arduino y ver el monitor serie, sin salir de la terminal.

Construida sobre [GuayabaTUIEngine](https://github.com/CebGIN/GuayabaTUIEngine),
que hoy vive copiado en `third_party/GuayabaTUIEngine` (ver
[Submodulo](#submodulo)).

```
┌─ SKETCHES ─────────────┬─ ARDUINO ──────────────────────────┐
│ Buscar sketch...       │ Puerto : /dev/ttyUSB0  Serial (USB) │
│ ├─ ▾ Practicas         │ USB    : VID 0x0403 PID 0x6001 ...  │
│ │  ├─   Practica1.cpp  │ Placa  : Arduino Nano              │
│ │  └─   Practica2.cpp  │ FQBN   : arduino:avr:nano:old       │
│ └─ ▸ Ejemplos          │ Acceso : OK                         │
│                        │ FLASH  [█░░░░░░░░░] 924/30720 B 3%  │
│                        │ RAM    [░░░░░░░░░░]   9/2048 B 0%   │
│                        │ [Abrir monitor] [Baud: 9600]        │
│                        │ PROBLEMAS 1 errores · p actividad   │
│                        │ ✖ Practica1.cpp:12  expected ';'    │
│                        │ [Compilar][Subir][Cancelar][Salir]  │
└────────────────────────┴─────────────────────────────────────┘
listo | Practica1.cpp | ? ayuda
```

## Que hace

- Arbol de directorios bajo la carpeta desde la que arrancas: expandir,
  colapsar, filtrar por nombre y refrescar sin perder el estado.
- **Editor externo**: `e` suspende la TUI y abre el archivo en `$VISUAL` /
  `$EDITOR` (o `nano`). Al volver, refresca el arbol.
- Compila con `arduino-cli` en un hilo aparte; la interfaz sigue respondiendo y
  el log se va viendo en vivo.
- **Panel de problemas**: parsea los errores y warnings del compilador, los
  mapea de vuelta a tus archivos originales y `Enter` abre el editor en la linea
  exacta.
- **Tamano del sketch**: barras de flash y RAM con bytes, limite y porcentaje,
  leidas de la salida de `arduino-cli`.
- **Configuracion desde la UI** (`F2`): puerto, FQBN y baudios, con guardado
  atomico en el INI. Ya no hace falta editar flags para cambiar de placa.
- **Acciones de archivo** (`a`): editar, nuevo sketch desde plantilla,
  duplicar, renombrar y borrar con confirmacion.
- **Busqueda global** (`g`): texto en todos los `.ino/.cpp/.h/.md...`, con salto
  a la linea.
- Sube el sketch seleccionado (compila y luego sube); `s` ademas abre el monitor.
- Panel con puerto, VID/PID, numero de serie, FQBN, permisos y errores de
  deteccion.
- Monitor serie con selector de baudios. Se cierra solo antes de subir y se
  reabre despues.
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
--fqbn FQBN           objetivo de arduino-cli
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

Por defecto el FQBN es `arduino:avr:nano:cpu=atmega328old`, el bootloader viejo
del Nano. Para un Nano con bootloader nuevo usa
`--fqbn arduino:avr:nano`, y para otras placas el FQBN que corresponda.

## Teclas

| Tecla | Accion |
|---|---|
| `↑` `↓` | mover el cursor por el arbol |
| `→` / `←` | expandir / colapsar; si esta colapsada, subir al padre |
| `Enter` / doble clic | abrir/cerrar carpeta; elegir archivo; abrir problema |
| `e` | editar el archivo seleccionado |
| `c` | compilar |
| `u` | compilar y subir |
| `s` | compilar, subir y abrir el monitor |
| `p` | alternar ACTIVIDAD / PROBLEMAS |
| `Tab` / `Shift+Tab` | cambiar el foco |
| `n` | nuevo sketch desde plantilla |
| `a` | menu de acciones de archivo |
| `g` | busqueda global |
| `F2` | configuracion de puerto, placa y baudios |
| `F1` o `?` | ayuda |
| `/` | ir al filtro de busqueda |
| `m` | abrir/cerrar el monitor serie |
| `r` | reescanear el arbol conservando lo expandido |
| `Esc` | salir del filtro/overlay y volver al arbol |
| `q` | salir |

Los atajos de letra no se disparan mientras escribes en el filtro o en un campo
de texto.

## Configuracion

Archivo por defecto: `~/.config/guayaba-arduino-tui/config.ini`.

```ini
# ruta raiz; vacio o ausente = directorio actual
root = /home/cebrian/Documentos/Code/URU/Micro/Arduino

# 'auto' usa el puerto que detecte arduino-cli
port = auto

fqbn = arduino:avr:nano:cpu=atmega328old
arduino_cli = arduino-cli
baud = 9600
max_depth = 4
show_hidden = false

# vacio = $VISUAL / $EDITOR / nano
editor = nano

# errors = campana al fallar; off = silencio
bell = errors
```

`F2` guarda estos valores (incluido el `root` actual) de forma atomica. Los
flags de la linea de comandos siguen teniendo prioridad en el siguiente
arranque; la TUI lo recuerda en el log.

## Problemas y mapeo de lineas

`arduino-cli` compila una copia en la cache, asi que los errores apuntan a
`~/.cache/guayaba-arduino-tui/sketches/...`. La app traduce:

- el `.ino` principal de la copia -> tu `.cpp` o `.ino` original;
- las cabeceras copiadas -> la cabecera de tu carpeta;
- los errores de librerias -> la ruta absoluta real.

`Enter` sobre un problema abre el editor en esa linea. Si el editor no entiende
`+N`, se abre el archivo y la linea queda anotada en ACTIVIDAD.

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
durante 24 h: dentro de ese plazo se usa sin
ejecutar `arduino-cli`; caducada se sigue mostrando mientras se refresca en
segundo plano. Los presets AVR (Nano con bootloader antiguo/nuevo, Uno y Mega
2560) siempre estan disponibles aunque falle `arduino-cli` o no haya cache.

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

Cubren el parser JSON, la configuracion y su guardado, el catalogo de placas y
su cache, el arbol (orden, expansion, filtro), los procesos (timeout y
cancelacion), el monitor serie con un pty, la conversion de `.cpp` a sketch, el
parser de errores y tamanos, las acciones de archivo, la busqueda y la
construccion del comando del editor.

## Submodulo

El motor esta copiado en `third_party/GuayabaTUIEngine` para que el proyecto
funcione sin red. Para formalizarlo:

```bash
git rm -r third_party/GuayabaTUIEngine
git submodule add https://github.com/CebGIN/GuayabaTUIEngine.git third_party/GuayabaTUIEngine
git commit -m "Usar GuayabaTUIEngine como submodulo"
```

El `CMakeLists.txt` no cambia: usa `add_subdirectory()` sobre esa ruta y, si no
existe, cae a `find_package(GuayabaTUIEngine)`.

## Limitaciones

- Una sola raiz por ejecucion.
- El editor es externo: la TUI no edita texto por si misma.
- No hay autocompletado ni resaltado de sintaxis.
- No administra librerias ni cores de Arduino.
- `F2` cambia placa/puerto/baudios, pero no el `root` ni `arduino_cli`.
- Los editores graficos necesitan `--wait` (por ejemplo `code --wait`); si no,
  la TUI vuelve antes de que guardes.
