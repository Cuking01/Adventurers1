struct Piece {
    int n;
    constexpr Piece(int x) : n(x) {}
    friend struct Group;

  private:
    constexpr Piece(const Piece& source) : n(source.n + 1) {}
    constexpr Piece& operator=(const Piece& source) {
        n = source.n + 2;
        return *this;
    }
};
struct Group {
    Piece first, second;
};

struct Stamp {
    int n;
    constexpr Stamp(int x) : n(x) {}
    friend struct Packet;

  private:
    constexpr Stamp(const Stamp& source) : n(source.n + 3) {}
    constexpr Stamp& operator=(const Stamp& source) {
        n = source.n + 4;
        return *this;
    }
};
struct Packet {
    Group group;
    Stamp stamp;
};
constexpr int run() {
    Packet first{Group{Piece{3}, Piece{6}}, Stamp{2}};
    Packet copy = first;
    int saved = copy.group.second.n + copy.stamp.n;
    first = copy;
    return saved * 10 + first.group.second.n + first.stamp.n;
}

static_assert(run() == 138);
int main() {
    return run();
}
