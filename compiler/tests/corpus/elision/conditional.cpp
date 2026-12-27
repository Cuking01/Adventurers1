int order = 0;

struct Choice {
    int id;
    Choice(int value) : id(value) { order = order * 10 + value; }
    Choice(const Choice&) = delete;
    Choice(Choice&&) = delete;
};

Choice pick(bool left) {
    return left ? Choice(3) : Choice(7);
}

int main() {
    Choice first = pick(false);
    Choice second = pick(true);
    return order * 100 + first.id * 10 + second.id;
}
