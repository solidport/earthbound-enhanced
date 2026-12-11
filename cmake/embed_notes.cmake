# Turns CHANGELOG.md into a C string so the Enhanced menu can show the
# release notes. cmake -DIN=<CHANGELOG.md> -DOUT=<file.c> -P embed_notes.cmake
file(READ "${IN}" hex HEX)
string(LENGTH "${hex}" n)
math(EXPR bytes "${n} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," body "${hex}")
file(WRITE "${OUT}" "/* generated from CHANGELOG.md */\nconst unsigned char eb_release_notes[] = {${body}0};\nconst unsigned int eb_release_notes_size = ${bytes};\n")
