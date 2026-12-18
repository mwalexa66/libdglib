#!/bin/sh
set -e

LIB_SRCS=""
for f in ../src/*.c; do
    case "$f" in
        */dllmain.c) ;;
        *) LIB_SRCS="$LIB_SRCS $f" ;;
    esac
done

gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 -I../src \
    sample_dgdirlist.c $LIB_SRCS -pthread -lm -o ./sample_dgdirlist

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_dgdirlist
