@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -O2 -I../src sample_dgdirlist.c ../lib/libdglib.dll.a -lm -o sample_dgdirlist.exe
