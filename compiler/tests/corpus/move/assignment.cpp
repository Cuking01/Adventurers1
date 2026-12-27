struct Slot {
    int count;

    Slot& operator=(const Slot& other) {
        count = other.count;
        return *this;
    }

    Slot& operator=(Slot&& other) {
        count = other.count;
        other.count = 0;
        return *this;
    }
};

int main() {
    Slot source{6};
    Slot copy{0};
    Slot target{0};
    (copy = source).count += 1;
    (target = static_cast<Slot&&>(source)).count -= 2;
    return source.count * 100 + copy.count * 10 + target.count;
}
