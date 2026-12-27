struct Settings {
    static int total;
    static int* get() { return &Settings::total; }
    int value;
    int* ordinary() { return &(Settings::value); }
};
int Settings::total = 3;
int main() {
    Settings s{6};
    *s.ordinary() += *Settings::get();
    auto ptr = &Settings::value;
    return s.*ptr;
}
