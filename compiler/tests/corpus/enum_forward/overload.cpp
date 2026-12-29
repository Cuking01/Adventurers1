enum class Mode;
enum class Action;

int select(Mode);
int select(Action);

template <class T> int lookup(T value) {
    return select(value);
}

enum class Mode { slow = 6 };
enum class Action { cast = 7 };

int select(Mode m) {
    return int(m) * 4;
}
int select(Action a) {
    return int(a) + 11;
}

int main() {
    return lookup(Mode::slow) + lookup(Action::cast);
}
