gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I ../src sample_mmap.c ../src/dgalloc.c ../src/mmap.c ../src/dgfilemap.c \
    ../src/dgstr.c ../src/dgdatetime.c -lm -o sample_mmap

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_mmap sample_guids.txt