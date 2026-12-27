int main() {
    int n = 7;
    int* p = &n;
    unsigned long long bits = reinterpret_cast<unsigned long long>(p);
    int* q = reinterpret_cast<int*>(bits);
    *q += 4;
    void* erased = static_cast<void*>(q);
    const void* readonly = erased;
    auto through = static_cast<const int*>(readonly);
    auto other = reinterpret_cast<char*>(&n);
    int* back = reinterpret_cast<int*>(other);
    *back += 3;
    return *through + n;
}
