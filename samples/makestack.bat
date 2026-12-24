@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src sample_stack.c ../src/dgalloc.c ../src/stack.c ../src/dggetline.c ../src/dgmapline.c ../src/sbuf.c ../src/dgdatetime.c -lm -o sample_stack.exe
