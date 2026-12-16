gcc -std=c89 -Wall -O0 -g -I ../src stress_xml.c ../src/sbuf.c ../src/dom.c ../src/xml.c -o stress_xml
valgrind --leak-check=full --show-leak-kinds=all ./stress_xml
