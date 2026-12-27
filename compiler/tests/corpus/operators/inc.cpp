struct Slot {
    int position;
    Slot& operator++() {
        position = (position + 1) % 5;
        return *this;
    }
    Slot operator++(int) {
        Slot old = *this;
        ++*this;
        return old;
    }
};

int main() {
    Slot slot{4};
    Slot old = slot++;
    int current = slot.position;
    Slot& advanced = ++slot;
    advanced.position += 2;
    return old.position * 100 + current * 10 + slot.position;
}
