@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src sample_httpconf.c ../src/dgalloc.c ../src/httpconf.c ../src/dom.c ../src/sbuf.c ../src/htab.c ../src/dgdatetime.c -lm -o sample_httpconf.exe
