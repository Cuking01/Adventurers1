struct Cost {
    int amount = 1;
    Cost& operator=(const Cost& source) {
        amount = source.amount + 1;
        return *this;
    }
    Cost& operator=(Cost&& source) {
        amount = source.amount + 2;
        source.amount = 0;
        return *this;
    }
};

struct Skill : Cost {
    int level = 0;
    Skill& operator=(const Skill&) = default;
    Skill& operator=(Skill&&) = default;
};

int main() {
    Skill source;
    Skill copy;
    Skill moved;
    source.amount = 4;
    source.level = 3;
    Skill& assigned = (copy = source);
    Skill& transferred = (moved = static_cast<Skill&&>(source));
    if (&assigned != &copy || &transferred != &moved) return -1;
    if (source.amount != 0 || source.level != 3) return -2;
    return copy.amount * 1000 + copy.level * 100 + moved.amount * 10 + moved.level;
}
