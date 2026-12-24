@echo off
copy /Y ..\lib\libdglib.dll . >nul
gcc -ansi -pedantic -Wall -Wextra -Werror -O2 -I../src sample_dgalloc.c ../lib/libdglib.dll.a -lm -o sample_dgalloc.exe
