@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src sample_html.c ../src/dgalloc.c ../src/html.c ../src/dom.c ../src/sbuf.c ../src/htab.c ../src/bitset.c ../src/mpool.c ../src/dgdatetime.c -lm -o sample_html.exe
