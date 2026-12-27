struct Reservation {
    int id;
    int count;
    Reservation(int value) : id(value), count(1) {}
    Reservation(const Reservation& src) : id(src.id), count(src.count + 1) {}
};

int uses(Reservation r) { return r.count; }

int main() {
    Reservation a(4);
    Reservation b = a;
    return a.count * 1000 + b.count * 100 + uses(b) * 10 + b.id;
}
