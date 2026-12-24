@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src teste6b.c ../src/dgalloc.c ../src/e6b.c ../src/mmap.c ../src/dggetopt.c -lm -o teste6b.exe
