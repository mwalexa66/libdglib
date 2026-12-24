@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src sample_sbuf.c ../src/dgalloc.c ../src/sbuf.c ../src/dggetline.c ../src/dgdatetime.c -lm -o sample_sbuf.exe
