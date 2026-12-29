namespace Mode {
enum class Value : unsigned { One = 1, Two = 2 } mode = Value::Two;
enum : unsigned { Red = 7, Green = 9 } color = Green, *selected = &color;
}
struct Flag {
    enum State { Dry = 3, Wet = 6 } state;
};
int main() {
    enum { Local = 25 } n = Local;
    Flag f{Flag::Wet};
    return int(Mode::mode) + int(*Mode::selected) + int(f.state) + int(n);
}
