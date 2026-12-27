constexpr char actions[][6] = {"wait", "use", "hit"};
constexpr char tag[] = "OK" "\0" R"(say)";

static_assert(sizeof("OK" "!") == 4 && "abc"[2] == 'c');
static_assert(sizeof(tag) == 7 && tag[2] == 0 && tag[3] == 's');
static_assert(actions[1][1] == 's' && actions[2][5] == 0);

constexpr char update(char replacement) {
    char text[] = "abcd";
    text[2] = replacement;
    return text[2];
}

int main() {
    constexpr char initial = update('x');
    return initial + actions[1][1] + tag[0];
}
