#!/bin/sh
# Genera src/symbols.h a partir del archivo .sym que produce rgblink al
# compilar el desensamblado (https://github.com/kaspermeerts/tetris).
#   uso: tools/gensyms.sh ruta/a/tetris.sym > src/symbols.h
# Solo se exportan etiquetas globales (sin '.'). Las de ROM llevan el prefijo
# ROM_ (para no chocar con las funciones portadas que llevan el mismo nombre);
# las de WRAM/HRAM (wFoo, hFoo) quedan tal cual.
# Con SYMBOLS_TABLE definido, el header también declara una tabla
# dirección -> nombre (la usa el verificador para reportar diferencias).
set -e
syms() {
    grep -v '^;' "$1" | tr -d '\r' | awk '$2 !~ /\./ { print toupper(substr($1, 4)), $2 }' | sort -u -k2,2
}
echo "/* Generado por tools/gensyms.sh a partir de tetris.sym. No editar a mano. */"
echo "#ifndef SYMBOLS_H"
echo "#define SYMBOLS_H"
echo
syms "$1" | awk '{ p = ($1 < "8000") ? "ROM_" : ""; printf "#define %-44s 0x%s\n", p $2, $1 }'
echo
echo "#ifdef SYMBOLS_TABLE"
echo "static const struct { unsigned short addr; const char *name; } symbol_table[] = {"
syms "$1" | sort -k1,1 | awk '{ printf "    { 0x%s, \"%s\" },\n", $1, $2 }'
echo "};"
echo "#endif"
echo
echo "#endif"
