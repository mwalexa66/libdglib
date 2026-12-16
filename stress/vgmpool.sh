gcc -g -O0 -Wall -Wextra -I../src mpool_stress.c ../src/mpool.c -o mpool_stress
valgrind --leak-check=full --show-leak-kinds=all ./mpool_stress