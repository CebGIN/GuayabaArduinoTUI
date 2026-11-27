# GuayabaArduinoTUI

TUI en C++17 para navegar tus sketches, compilarlos, cargarlos en un Arduino y
ver el monitor serie, sin salir de la terminal.

Construida sobre [GuayabaTUIEngine](https://github.com/CebGIN/GuayabaTUIEngine),
que hoy vive copiado en `third_party/GuayabaTUIEngine` (ver
[Submodulo](#submodulo)).

```
┌─ SKETCHES ─────────────┬─ ARDUINO ──────────────────────────┐
│ Buscar sketch...       │ Puerto : /dev/ttyUSB0  Serial (USB) │
│ ├─ ▾ Practicas         │ USB    : VID 0x0403 PID 0x6001 ...  │
│ │  ├─   Practica1.cpp  │ Placa  : no identificada ...        │
│ │  └─   Practica2.cpp  │ FQBN   : arduino:avr:nano:old       │
│ └─ ▸ Ejemplos          │ Acceso : OK                         │
│                        │ [Abrir monitor] [Baud: 9600]        │
│                        │ ┌ ACTIVIDAD ──────────────────────┐ │
│                        │ │ [12:00:01] [info] raiz: ...     │ │
│                        │ └─────────────────────────────────┘ │
│                        │ [Compilar] [Subir] [Cancelar] [Salir]│
└────────────────────────┴─────────────────────────────────────┘
```

## Que hace

- Arbol de directorios bajo la carpeta desde la que arrancas: expandir,
  colapsar, filtrar por nombre y refrescar sin perder el estado.
- Compila con `arduino-cli` en un hilo aparte; la interfaz sigue respondiendo y
  el log se va viendo en vivo.
- Sube el sketch seleccionado (compila y luego sube) y muestra el resultado.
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
--max-depth N         profundidad del arbol (4 por defecto)
--show-hidden         incluye archivos ocultos
--config ARCHIVO      INI de configuracion
-h, --help
```

Por defecto el FQBN es `arduino:avr:nano:cpu=atmega328old`, el bootloader viejo
del Nano. Para un Nano con bootloader nuevo usa
`--fqbn arduino:avr:nano`, y para otras placas el FQBN que corresponda.

## Teclas

| Tecla | Accion |
|---|---|
| `↑` `↓` | mover el cursor por el arbol |
| `→` | expandir la carpeta |
| `←` | colapsar; si ya esta colapsada, subir al padre |
| `Enter` / doble clic | abrir/cerrar carpeta; elegir archivo |
| `/` | ir al filtro de busqueda |
| `Tab` | cambiar el foco entre arbol, filtro y botones |
| `c` | compilar el archivo seleccionado |
| `u` | compilar y subir |
| `m` | abrir/cerrar el monitor serie |
| `r` | reescanear el arbol conservando lo expandido |
| `Esc` | salir del filtro y volver al arbol |
| `q` | salir |

Los atajos `c/u/m/r/q` no se disparan mientras escribes en el filtro.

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
```

Los flags de la linea de comandos pisan el archivo.

## Cache de sketches

Cada compilacion copia el archivo elegido (y sus cabeceras) a:

```
~/.cache/guayaba-arduino-tui/sketches/<nombre>-<hash>/<nombre>/
```

Para un `.cpp`, el destino es `<nombre>/<nombre>.ino` (la carpeta y el archivo
deben llamarse igual, lo exige arduino-cli); para un `.ino`, se copian tambien
las demas pestanas `.ino` y las cabeceras de la misma carpeta. Nunca se escribe
en tu carpeta de origen.

## Pruebas

```bash
cmake -S . -B build-tests -DGUAYABA_ARDUINO_TUI_TESTS=ON
cmake --build build-tests -j
./build-tests/guayaba_arduino_tests
```

Cubren el parser JSON, la configuracion, el arbol (orden, expansion, filtro),
los procesos (timeout y cancelacion), el monitor serie con un pty y la
conversion de `.cpp` a sketch.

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
- El FQBN y el puerto se eligen por configuracion o flags, no desde la TUI.
- No edita archivos: selecciona, compila, sube y monitorea.
