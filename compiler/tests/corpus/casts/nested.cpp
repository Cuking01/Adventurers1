int examine(const int* const* x) {
    return **x;
}
int rank(int**) {
    return 2;
}
int rank(const int* const*) {
    return 3;
}
int main() {
    int n = 4;
    int* p = &n;
    int** out = &p;
    const int* const* view = out;
    const int* readonly = &n;
    int*& changed = const_cast<int*&>(readonly);
    ++*changed;
    auto merged = n > 1 ? out : &readonly;
    return rank(out) * 100 + rank(view) * 10 + examine(merged) + examine(out);
}
