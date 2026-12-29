#include <string.h>

int main() {
    char out[16]{};
    if (strcpy(out, "ab") != out || strcat(out, "cd") != out) return -1;
    if (strncat(out, "efgh", 2) != out || strcmp(out, "abcdef")) return -2;
    if (strncmp(out, "abcXX", 3) || strncmp(out, "abcXX", 4) <= 0) return -3;
    if (strncmp("a", "ab", 2) >= 0 || strncmp("a", "b", 0)) return -4;
    size_t n = strlen(out);
    if (strncpy(out, "x", 4) != out || out[1] || out[2] || out[3] || out[4] != 'e') return -5;
    strncpy(out, "ABCDE", 3);
    if (strcmp(out, "ABC") || out[4] != 'e') return -6;
    char copied[16]{};
    memcpy(copied, out, n + 1);
    memmove(copied + 1, copied, 4);
    memset(copied, '0', 1);
    if (strcmp(copied, "0ABC") || memcmp(copied + 1, out, 4)) return -7;
    return strlen(copied) + n;
}
