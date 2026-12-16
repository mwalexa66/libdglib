gcc -g -O0 -Wall -Wextra -I../src heap_stress.c ../src/heap.c -o heap_stress
valgrind --leak-check=full --show-leak-kinds=all ./heap_stress