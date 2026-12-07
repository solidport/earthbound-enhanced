# Turns data/codemap.bin into a C array so the engine carries it.
# cmake -DIN=<codemap.bin> -DOUT=<file.c> -P embed_codemap.cmake
file(READ "${IN}" hex HEX)
string(LENGTH "${hex}" n)
math(EXPR bytes "${n} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," body "${hex}")
file(WRITE "${OUT}" "/* generated from data/codemap.bin */\nconst unsigned char eb_codemap[] = {${body}};\nconst unsigned int eb_codemap_size = ${bytes};\n")
