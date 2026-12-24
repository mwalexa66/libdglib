@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src sample_slist.c ../src/dgalloc.c ../src/slist.c ../src/dgfilemap.c ../src/dgstr.c ../src/dgdatetime.c -lm -o sample_slist.exe
