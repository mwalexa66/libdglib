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
    sample_default_xml.c default_xml_data.c $LIB_SRCS -pthread -lm \
    -o ./sample_default_xml

rm -f default.xml
echo "=== Pass 1: Valgrind rebuild-from-scratch (default.xml missing) ==="
valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_default_xml -v

echo "=== Pass 2: Valgrind load-existing (default.xml present) ==="
valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_default_xml
