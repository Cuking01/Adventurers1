using Transform = int (*)(int);
int triple(int n) {
    return n * 3;
}
union Value {
    int amount;
    int* address;
    Transform callback;
    double multiplier;
};
#ifdef __ADVCC__
static_assert(sizeof(Value) == 1);
#endif
Value make(int n) {
    Value v{n};
    if (n & 1) v.callback = triple;
    return v;
}
int main() {
    Value v = make(1);
    Value a = make(2);
    auto callback = v.callback;
    v.address = &a.amount;
    Value copy = v;
    *copy.address = callback(7);
    v.multiplier = 1.25;
    copy = v;
    return a.amount + int(copy.multiplier * 8);
}
