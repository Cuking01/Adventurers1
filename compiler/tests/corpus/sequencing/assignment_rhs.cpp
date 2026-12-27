int n = 7;
struct Store {
    int before;
    int after;
    Store& operator=(int value) {
        before = value;
        return *this;
    }
    Store& operator+=(int& value) {
        after = ++value;
        return *this;
    }
};
Store& receiver(Store& s) {
    n += 10;
    return s;
}
int main() {
    Store s{};
    receiver(s) = n;
    receiver(s) += n;
    return s.before * 10000 + s.after * 100 + n;
}
