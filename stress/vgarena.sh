gcc -g -O0 -Wall -Wextra -I../src arena_stress.c ../src/arena.c -o arena_stress
valgrind --leak-check=full --show-leak-kinds=all ./arena_stress