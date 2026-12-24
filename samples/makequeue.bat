@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src sample_queue.c ../src/dgalloc.c ../src/queue.c ../src/dggetline.c ../src/dgmapline.c ../src/sbuf.c ../src/dgdatetime.c -lm -o sample_queue.exe
