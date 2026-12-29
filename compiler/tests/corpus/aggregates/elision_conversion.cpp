struct Pair { int x, y; };
struct Proxy {
    operator Pair() const { return {11, 13}; }
};
struct Hook { int (*run)(int); };
int add(int n) { return n + 1; }
int add(int n, int m) { return n + m; }
Hook tasks[]{add, &add};
int main() {
    Proxy value;
    Pair rows[]{1, 2, value, 5, 8};
    static_assert(sizeof(rows) == 3 * sizeof(Pair));
    return tasks[0].run(rows[1].x) + tasks[1].run(rows[1].y) + rows[0].y + rows[2].x;
}
