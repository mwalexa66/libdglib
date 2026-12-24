#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_dgthread.c ../src/dgalloc.c ../src/dgthread.c \
    ../src/dgdatetime.c -pthread -lm -o ./sample_dgthread

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_dgthread
