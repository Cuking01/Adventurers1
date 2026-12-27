int add(int n) {
    return n + 2;
}
int twice(int n) {
    return 2 * n;
}
struct Action {
    int (*fn)(int);
    const char* name;
};
constinit Action ops[2] = {{add, "add"}, {twice, "twice"}};
int main() {
    int n = ops[0].fn(4);
    ops[0] = ops[1];
    return ops[0].fn(n) + ops[0].name[0];
}
