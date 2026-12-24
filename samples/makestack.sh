#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_stack.c ../src/dgalloc.c ../src/stack.c ../src/dggetline.c \
    ../src/dgmapline.c ../src/sbuf.c ../src/dgdatetime.c -lm -o ./sample_stack

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_stack sample_input.txt
