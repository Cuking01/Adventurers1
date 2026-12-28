struct Group {
    template <class> struct Metric;
};
template <class T> struct Group::Metric {
    T v;
    int read() const { return int(v); }
};
template <class T> struct Group::Metric<T*> {
    T* p;
    int read() const { return int(*p) + 5; }
};
template <> struct Group::Metric<int*> {
    int* p;
    int read() const { return *p + 10; }
};

int main() {
    int hp = 12;
    double mp = 3.5;
    Group::Metric<int> direct{5};
    Group::Metric<double*> generic{&mp};
    Group::Metric<int*> chosen{&hp};
    return direct.read() * 100 + generic.read() * 10 + chosen.read();
}
