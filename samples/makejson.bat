@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src sample_json.c ../src/dgalloc.c ../src/json.c ../src/dom.c ../src/sbuf.c ../src/dgdatetime.c -lm -o sample_json.exe
