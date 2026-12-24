@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src sample_avl.c ../src/dgalloc.c ../src/avl.c ../src/dgfilemap.c ../src/dgstr.c ../src/dgdatetime.c -lm -o sample_avl.exe
