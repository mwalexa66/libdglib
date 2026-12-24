@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src sample_bitset.c ../src/dgalloc.c ../src/bitset.c ../src/dgdatetime.c -lm -o sample_bitset.exe
