struct Name {
    const char* text;
    Name(const char* t) : text(t) {}
};
struct Group {
    const char* keys[2];
    Name members[2];
    char code[4];
    int value;
};
struct Table {
    char words[2][4];
};
int main() {
    Group team{"aa", "bb", "red", "ice", "hi", 7};
    Table row{"abc", "def"};
    char label[] = {"bar"};
    char text[6]{"cold"};
    return team.keys[1][0] - 'b' + team.members[1].text[1] - 'a' + team.code[0] - 'f'
         + team.value + row.words[1][2] - 'b' + sizeof(label) / sizeof(char) + text[5];
}
