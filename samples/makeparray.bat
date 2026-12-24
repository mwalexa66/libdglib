@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src sample_parray.c ../src/dgalloc.c ../src/parray.c ../src/dgfilemap.c ../src/dgstr.c ../src/dgdatetime.c -lm -o sample_parray.exe
