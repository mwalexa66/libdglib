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
    samplexmldom.c $LIB_SRCS -pthread -lm -o ./samplexmldom

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./samplexmldom
