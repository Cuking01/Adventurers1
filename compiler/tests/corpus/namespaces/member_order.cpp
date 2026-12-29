namespace game {
int rank(int) {
    return 1;
}

struct Hero {
    int lookup() const { return rank(10); }
    int action() const {
        return [this]() { return rank(20); }();
    }
    int rank(int n) const { return n; }
};

struct Rule {
    static int lookup() { return rank(12); }
    static int rank(int n) { return n; }
};
} // namespace game

int main() {
    return game::Hero{}.lookup() + game::Hero{}.action() + game::Rule::lookup();
}
