#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_dgmapline.c ../src/dgalloc.c ../src/dgmapline.c ../src/dggetline.c \
    ../src/sbuf.c ../src/dgdatetime.c -lm -o ./sample_dgmapline

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_dgmapline
