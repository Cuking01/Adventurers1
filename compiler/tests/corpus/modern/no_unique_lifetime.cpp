int events = 0;
struct Hook final {
    Hook() { events = events * 10 + 1; }
    Hook(const Hook&) { events = events * 10 + 2; }
    Hook& operator=(const Hook&) { events = events * 10 + 3; return *this; }
    ~Hook() { events = events * 10 + 4; }
};
struct Holder {
    int data = 42;
    [[no_unique_address]] Hook hook;
};

static_assert(sizeof(Holder) == sizeof(int));
int main() {
    {
        Holder h;
        Holder q(h);
        q.data = 7;
        h.hook = q.hook;
        if (h.data != 42 || q.data != 7) return -1;
        q = h;
        if (q.data != 42) return -2;
    }
    return events;
}
