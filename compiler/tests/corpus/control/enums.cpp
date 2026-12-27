namespace Battle {
enum class Phase { opening = 4, mid, end = 8 };

int award(Phase p) {
    switch (p) {
    case Phase::opening: return 25;
    case Phase::mid: return 50;
    case Phase::end: return 100;
    }
    return 0;
}
}

int main() {
    using Battle::Phase;
    if (int first = Battle::award(Phase::opening); first > 10)
        return first * Battle::award(Phase::mid);
    return Battle::award(Phase::end);
}
