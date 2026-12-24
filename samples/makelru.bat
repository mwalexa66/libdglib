@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src sample_lru.c ../src/dgalloc.c ../src/lru.c ../src/htab.c ../src/dlist.c ../src/mpool.c ../src/dgfilemap.c ../src/dgstr.c ../src/dgdatetime.c -lm -o sample_lru.exe
