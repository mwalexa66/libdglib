@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT=__declspec(dllimport) -g3 -O0 -I../src sample_dgdatetime.c ../lib/libdglib.dll.a -lm -o sample_dgdatetime.exe
