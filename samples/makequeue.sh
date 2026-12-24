#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_queue.c ../src/dgalloc.c ../src/queue.c ../src/dggetline.c \
    ../src/dgmapline.c ../src/sbuf.c ../src/dgdatetime.c -lm -o ./sample_queue

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_queue sample_input.txt
