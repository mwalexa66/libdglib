@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src sample_mpool.c ../src/dgalloc.c ../src/mpool.c ../src/avl.c ../src/dgstr.c ../src/dgdatetime.c -lm -o sample_mpool.exe
