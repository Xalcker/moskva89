# Avisos

La [licencia MIT](LICENSE) de este repositorio cubre únicamente el código escrito para este
proyecto. No otorga ningún derecho sobre lo siguiente.

## Tetris

Tetris es marca registrada de The Tetris Company. El juego original para Game Boy, Tetris
(JUE) (V1.1), es © 1987 Elorg, © 1989 Bullet-Proof Software y © 1989 Nintendo. Este proyecto
no está afiliado a ninguna de esas empresas ni cuenta con su aprobación, y usa el nombre
"Tetris" solo para describir con qué programa es compatible.

## Datos del juego

Este repositorio **no contiene datos del juego**: ni la ROM, ni gráficos, ni música, ni
tilemaps. El programa los extrae, en la computadora de cada usuario, de una ROM que el propio
usuario debe aportar, y los guarda en una carpeta (`assets/`) que no se distribuye. Lo mismo
vale para el ícono que se genera a partir de ellos (`icon.ico`).

Lo que sí contiene el repositorio:

- **Un port en C de la lógica del juego.** Las rutinas se tradujeron una por una, así que
  reproducen el comportamiento del programa original.
- **`src/symbols.h`.** Son los nombres y direcciones de las etiquetas del desensamblado.

## El desensamblado

El port se hizo a partir del desensamblado [kaspermeerts/tetris](https://github.com/kaspermeerts/tetris),
de Kasper Meerts, que **no publica una licencia**. Los nombres de las rutinas, varios comentarios
y `src/symbols.h` provienen de él. Si vas a redistribuir este proyecto, considera pedir
permiso a su autor.

## Dependencias

- [SDL2](https://www.libsdl.org/) (licencia zlib), enlazada al compilar.
