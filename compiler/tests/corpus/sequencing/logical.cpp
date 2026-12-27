int order = 0;

struct Gate {
    bool open;
};

Gate check(int id, bool open) {
    order = order * 10 + id;
    return {open};
}

bool operator&&(Gate left, Gate right) {
    order = order * 10 + 3;
    return left.open && right.open;
}

int main() {
    // Operator notation orders the two calls. The overload consumes both.
    bool accepted = check(1, false) && check(2, true);
    return accepted ? -1 : order;
}
