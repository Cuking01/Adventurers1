struct Pair { int x, y; };
int calls;
Pair make() { ++calls; return {5, 7}; }
int main() {
    int n = 4;
    Pair* rows = new Pair[n]{1, 3, make(), {11, 13}, 17};
    int total = calls;
    for (int i = 0; i < n; ++i)
        total += (i + 1) * rows[i].x + (i + 3) * rows[i].y;
    delete[] rows;
    return total;
}
