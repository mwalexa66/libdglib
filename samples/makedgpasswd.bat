@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -O2 -I../src sample_dgpasswd.c ../lib/libdglib.dll.a -lm -o sample_dgpasswd.exe
