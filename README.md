# Moskva 89

Port a C99 de **Tetris (JUE) (V1.1)** para Game Boy, rutina por rutina, a partir del
desensamblado de [kaspermeerts/tetris](https://github.com/kaspermeerts/tetris).

Este repositorio **no contiene datos del juego**. La primera vez que corres el juego, extrae
los gráficos, la música y los datos de tu propia ROM (validada por SHA-1) a la carpeta
`assets/`. A partir de ahí la ROM ya no hace falta.

## Requisitos

- Tu ROM `Tetris (JUE) (V1.1) [!].gb`, con SHA-1 `74591cc9501af93873f9a5d3eb12da12c0723bbc`.
- Un compilador de C99 y SDL2:
  - **Windows**: [MSYS2](https://www.msys2.org/). Desde la terminal *UCRT64*, instala:
    `pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-pkgconf make`
  - **Linux**: `gcc`, `make`, `pkg-config` y `libsdl2-dev` (o el equivalente de tu distribución).
  - **macOS**: `brew install sdl2 pkg-config`

## Compilar y jugar

```sh
make
./moskva89 "Tetris (JUE) (V1.1) [!].gb"    # solo la primera vez
./moskva89                                # las siguientes
```

En la primera corrida también sirve copiar la ROM como `tetris.gb` junto al ejecutable. En
Windows el `.exe` lleva SDL2 enlazado de forma estática, así que no necesita DLLs.

| Game Boy | Teclado          | Control         |
|----------|------------------|-----------------|
| Cruceta  | Flechas          | D-pad           |
| A        | X                | B (Xbox)        |
| B        | Z                | A (Xbox)        |
| Start    | Enter            | Start           |
| Select   | Shift derecho / Retroceso | Back   |

## Menús

La ventana tiene una barra de menús, dibujada por el propio juego para verse igual en Windows,
Linux y macOS. Se usa con el ratón, o con `Alt`/`F10` y las flechas.

| Menú | Opciones |
|---|---|
| **Juego** | Reiniciar (`Ctrl+R`), Pausa (`P`), Guardar récords, Borrar récords, Un jugador, Dos jugadores en esta PC, Salir |
| **Red** | Crear partida (muestra tu puerto e IP), Unirse a partida, Desconectar, retraso de entrada |
| **Video** | Paleta: verde DMG, Game Boy Pocket o grises (`F2` las rota); tamaño ×1 a ×6; pantalla completa (`F11` o `Alt+Enter`) |
| **Audio** | Sonido (`Ctrl+M`) y volumen |
| **Idioma** | Español o English (cada uno aparece en su propio idioma). La primera vez se usa el del sistema. |
| **Ayuda** | Controles (`F1`), datos del juego, acerca de |

Los textos de la interfaz están en `src/i18n.c`: agregar un idioma es agregar una columna a esa
tabla y su código en `LANG_*`. El nombre del programa está en un solo lugar, `src/app.h`.

## Ícono

El ícono es la cúpula de la pantalla de título, sacada de tus propios datos: el juego corre
hasta el título y recorta esa zona. Así no hay arte del juego en el código.

- **Ventana y barra de tareas:** se genera solo, cada vez que abres el juego.
- **El `.exe` en Windows** (el que ves en el Explorador): genera el `.ico` una vez y recompila;
  el Makefile lo incrusta si existe.

  ```sh
  ./moskva89 --make-icon icon.ico
  make
  ```

`icon.ico` está en `.gitignore`: es arte derivado del juego, igual que `assets/`.

Mientras un menú o un diálogo está abierto, el juego se pausa (salvo en red). Las preferencias
(paleta, tamaño, sonido, retraso, última dirección) se guardan en `settings.ini`, junto al
ejecutable.

## Récords guardados (mejora)

El cartucho original pierde las tablas de récords al apagarse: viven en la RAM (`$D000-$D761`)
y `Init` las borra al encender, aunque un soft reset sí las conserva. Con **Juego > Guardar
récords** (activado por omisión), las tablas se guardan en `scores.dat`, junto al ejecutable,
cada vez que cambian (no a mitad de escribir un nombre) y al salir. Al encender se copian de
vuelta en la RAM justo después de que `Init` la borra, así que el juego original las encuentra
donde siempre y no cambia nada más de su lógica.

Solo aplica en modo de un jugador: el modo 2P no usa las tablas, y en red las dos consolas tienen
que arrancar idénticas. Con la opción apagada, el juego se comporta como el cartucho. **Borrar
récords…** vacía todas las tablas, previa confirmación.

## Datos del juego (assets)

La primera corrida extrae de la ROM solo lo que el port usa, en `assets/` junto al ejecutable:

| Carpeta | Contenido |
|---|---|
| `gfx/` | Los cuatro tilesets como BMP de 4 tonos de gris: fuente, título, juego, multijugador y Buran. **Se pueden editar**; cualquier editor que guarde BMP sin compresión sirve. |
| `tilemaps/` | Las pantallas (título, menús, campos de juego, victoria…) |
| `data/` | Tablas, textos, sprites y coordenadas, cada uno con el nombre de su etiqueta en el desensamblado |
| `demo/` | Los controles grabados de los dos demos |
| `audio/` | El driver de sonido original y la música |

`manifest.txt` lista cada archivo con su dirección y tamaño. Para volver a extraer:
`moskva89 --extract ruta/a/la/rom.gb`. En red, ambos jugadores deben tener los mismos datos: si
alguno editó sus assets, la conexión lo detecta y no arranca la partida.

Mientras juega, el port avisa en la consola si llegara a leer un byte que no viene en los
assets. Así se encontró que el driver de sonido original lee `$0000-$0001` al seguir el puntero
nulo de un canal sin música; esos dos bytes van en `audio/null_pointer.bin`.

## Dos jugadores

El modo 2P del original (Mario contra Luigi por cable link) funciona de tres formas. En todas,
el jugador 1 elige **2PLAYER** en el título y presiona Start.

**En la misma ventana**, con dos pantallas lado a lado:

```sh
./moskva89 --local2p
```

| Game Boy | Jugador 1 | Jugador 2 |
|----------|-----------|-----------|
| Cruceta  | W A S D   | Flechas   |
| A        | G         | M         |
| B        | F         | N         |
| Start    | E         | Enter     |
| Select   | Q         | Shift derecho |

Con dos controles conectados, el primero es del jugador 1 y el segundo del jugador 2.

**En red** (dos computadoras, o dos ventanas en la misma computadora):

```sh
./moskva89 --host                 # jugador 1 (Mario); escucha en el puerto 5005
./moskva89 --join 192.168.0.10    # jugador 2 (Luigi); la IP del anfitrión
```

- **Dos ventanas en la misma PC:** usa `--join 127.0.0.1`. Cada ventana lee el teclado solo
  cuando tiene el foco.
- **Puerto:** `--host 6000` y `--join EQUIPO:6000` usan otro puerto.
- **Retraso de entrada:** `--delay N`; por omisión, 4 cuadros (67 ms). Lo decide el anfitrión.
  Súbelo si la conexión es lenta: el juego se pausa un instante cada vez que falta el botón
  del otro.
- **Por internet:** el anfitrión tiene que abrir o redirigir el puerto TCP en su router.
  Windows puede pedir permiso en el firewall la primera vez que usas `--host`.

Cada computadora simula **las dos consolas** unidas por un cable link emulado, y por la red solo
viajan los botones de cada cuadro. Como la simulación es determinista, ambas llegan exactamente al
mismo estado. Cada 2 segundos comparan una suma de comprobación; si alguna vez difieren, el título
de la ventana dice **DESINCRONIZADO**.

## Estado

| Fase | Estado |
|---|---|
| 1. Carga y validación de la ROM | ✅ |
| 2. Emulador de referencia, verificador y prueba diferencial | ✅ |
| 3. PPU (fondo, ventana, sprites) y capa SDL | ✅ |
| 4. Juego de un jugador completo: título, menús, Tipo A, Tipo B, pausa, demos, récords, bailarines, Buran y cohetes | ✅ verificado contra la ROM |
| 5. Audio: driver original + emulación del APU | ✅ |
| 6. Dos jugadores: local y en red | ✅ verificado contra la ROM, estado por estado |
| 7. Filtros de video (LCD del DMG) | pendiente |

Elegir 2PLAYER sin otra consola se comporta como en el hardware: el cursor regresa a 1PLAYER.

## Cómo está hecho

- **`src/gb.c`**: mapa de memoria del DMG (ROM, VRAM, WRAM, OAM, I/O, HRAM), joypad, DIV y DMA.
  El código portado lee y escribe en las **mismas direcciones** que el original. Así se
  conservan sus rarezas (copias de más, desbordes de 8 bits, filas duplicadas) y se puede
  comparar la RAM contra la ROM corriendo en un emulador.
- **El port**, rutina por rutina; cada función lleva el nombre de su rutina en `tetris.asm`:
  - `src/tetris.c`: Init, MainLoop, VBlank, despachador de estados, copyright, título y serial.
  - `src/menus.c`: tipo de juego, música, nivel, altura y la tabla de récords.
  - `src/gameplay.c`: piezas, gravedad, rotación, colisiones, líneas, puntaje, pausa, demos,
    game over, marcador del Tipo B y bailarines.
  - `src/endings.c`: captura del nombre, despegue del Buran y cohetes.
  - `src/multiplayer.c`: el modo 2P completo (música, alturas, intercambio de basura y piezas,
    medidor de altura, líneas de castigo, pausa compartida, victoria, derrota y deuce).
  - `src/sprites.c`: el renderizador de sprites del juego.
- **Dos consolas en un proceso**: todo el estado de una consola (memoria, planificador, pantalla
  y APU) vive en el struct `GB`; `tetris_pair_*` alterna entre dos. `src/link.c` emula el cable:
  la consola con reloj interno intercambia su SB con la otra en cuanto esta se arma. Las rutinas
  del original que esperan al otro Game Boy a mitad de un cuadro (`GameState_19`) son
  reanudables: si el otro todavía no contesta, la vuelta del MainLoop se pausa y la otra consola
  avanza.
- **Red**: `src/net.c` (sockets TCP portables) y `src/netplay.c` (lockstep con retraso de entrada).
- **Assets**: `src/assets.c` extrae y vuelve a armar la memoria del juego (BMP de 8, 24 o 32 bits
  incluidos), sin depender de SDL.
- **Interfaz**: `src/ui_font.c` (fuente de mapa de bits propia, con acentos), `src/ui_menu.c`
  (barra de menús y diálogos), `src/settings.c` (preferencias) y `src/main_sdl.c` (la
  aplicación: modos, red, audio y ventana).
- **`src/audio.c`**: el driver de sonido **no se traduce**: su código máquina original corre
  en un núcleo SM83 (`src/sm83.c`) sobre la memoria del port, y programa los registros de
  sonido exactamente como el cartucho. **`src/apu.c`** sintetiza esos registros (dos pulsos con
  sweep, onda, ruido, frame sequencer, paneo y filtro pasa-altos).
- **`src/ppu.c`**: compone cada cuadro como lo haría la PPU: límite de 10 sprites por
  línea, prioridad por X, OBJ detrás de BG, flips, paletas y ventana.
- **`src/symbols.h`**: direcciones de todas las etiquetas del desensamblado. Lo genera
  `tools/gensyms.sh` a partir del `tetris.sym` que produce RGBDS. Las etiquetas de ROM llevan
  el prefijo `ROM_`.
- **Tiempo**: un cuadro dura 70224 ciclos (59.7275 Hz). Las esperas activas del original
  (`DisableLCD`, la de LY en `Init`) consumen el resto del cuadro, igual que en el hardware.
- **Aleatoriedad**: el juego usa el registro DIV como RNG, y su valor depende del ciclo exacto
  en que se lee. El port lo aproxima contando accesos a memoria y el costo de los bucles que
  lo consumen, así que la distribución de piezas es la del original, pero la secuencia
  concreta no coincide con la de una consola real. En el verificador se inyecta el valor exacto.

## Verificador

`moskva89_verify` corre la ROM original en una máquina de referencia (`src/refgb.c`, con el mismo
núcleo SM83) y el port en paralelo, con los mismos controles. Al inicio de cada vuelta del
MainLoop compara VRAM, WRAM, OAM, HRAM y los registros de video y sonido, byte por byte, y se
detiene en la primera diferencia indicando la dirección y la etiqueta del desensamblado.

```sh
./moskva89_verify tetris.gb --frames 50000 --seed 3 --key 300:08 --key 700:08
```

| Opción | Qué hace |
|---|---|
| `--frames N` | Cuadros a correr |
| `--seed S` | Semilla de los controles pseudoaleatorios |
| `--mask HEX` | Botones que puede usar el azar (formato `PADF_*`); se combina con `--key` |
| `--key CUADRO:MASCARA` | Mantiene esos botones en ese cuadro |
| `--poke CUADRO:DIR:VALOR` | Escribe un byte en ambas máquinas, p. ej. para forzar un final |

Al terminar reporta cuántas vueltas fueron idénticas y qué estados del juego se visitaron.

## Prueba diferencial por estado

En 2P, el momento exacto en que llega cada byte por el cable depende de cómo se alinean los
relojes de las dos consolas. Ni en el hardware está fijo, así que comparar cuadro por cuadro no
tiene sentido. `moskva89_fuzz` verifica la lógica de otra forma: juega partidas de uno y dos
jugadores con controles al azar y, antes de despachar cada estado, ejecuta ese estado dos veces
desde la misma copia de las consolas: una con el port y otra con el código de la ROM en el núcleo
SM83, sobre el mismo bus y el mismo cable. Después compara toda la memoria de ambas consolas. En
una de cada dos revisiones altera antes bytes relevantes (botones, banderas seriales, bytes
recibidos, victorias) para forzar ramas poco comunes.

```sh
./moskva89_fuzz tetris.gb --seeds 8 --frames 30000
```

Resultado actual: 1.4 millones de revisiones, 356 mil con mutaciones, y ninguna diferencia.

### Verificar los assets

Las dos herramientas aceptan `--assets DIR`: el port corre con la memoria armada desde los
assets extraídos, mientras la referencia (o el código original, en `moskva89_fuzz`) sigue
corriendo desde la ROM. Si a los assets les faltara o les sobrara algo, aparece una diferencia
o un aviso de lectura fuera de los assets.

```sh
./moskva89_verify tetris.gb --assets assets --frames 40000 --seed 3 --key 300:08 --key 700:08
./moskva89_fuzz tetris.gb --assets assets --seeds 3
```

### Pruebas sin ventana

```sh
./moskva89 rom.gb --frames 600 --key 590:10 --dump cuadro.bmp --wav audio.wav
./moskva89 rom.gb --local2p --frames 20000 --key 300:08 --key2 300:08 --key 600:10 \
         --key 620:08 --key 800:08 --key 900:08 --random 7 --from 950 --trace
```

La primera corre 600 cuadros, presiona Derecha (`0x10`, formato `PADF_*`) en el cuadro 590 y
guarda el último cuadro como BMP y todo el audio como WAV. La segunda entra al modo 2P y juega al
azar con ambas consolas, mostrando cada cambio de estado. Con `--host`/`--join`, el mismo modo
sin ventana juega en red y al final muestra la suma de comprobación, que debe coincidir en los
dos lados.

### Regenerar `symbols.h`

Compila el desensamblado con RGBDS 0.6.x. Antes hay que generar los gráficos, quitando los
tiles vacíos del final de cada PNG:

```sh
rgbgfx -d 1 -x 9  -o gfx/font.1bpp gfx/font.png
rgbgfx      -x 9  -o gfx/copyrightandtitlescreen.2bpp gfx/copyrightandtitlescreen.png
rgbgfx      -x 11 -o gfx/configandgameplay.2bpp gfx/configandgameplay.png
rgbgfx      -x 1  -o gfx/multiplayerandburan.2bpp gfx/multiplayerandburan.png
make        # el SHA-1 resultante debe coincidir con rom.sha1
```

Luego:

```sh
tools/gensyms.sh ruta/a/tetris.sym > src/symbols.h
```

## Licencia

El código de este proyecto está bajo la [licencia MIT](LICENSE). Esa licencia cubre solo el
código propio; lee [NOTICE.md](NOTICE.md) para lo que no cubre: la marca Tetris, el programa
original de Game Boy y el desensamblado del que se partió.
