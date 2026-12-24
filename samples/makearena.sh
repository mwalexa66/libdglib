#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_arena.c ../src/dgalloc.c ../src/arena.c ../src/dgfilemap.c \
    ../src/dgstr.c ../src/dgdatetime.c -lm -o ./sample_arena

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_arena sample_guids.txt
