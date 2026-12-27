int main() {
    int mana = 8;
    int& resource = mana;
    decltype(mana) snapshot = mana;
    decltype((mana)) current = mana;
    decltype(resource) alias = resource;
    current -= 3;
    alias += 1;
    return snapshot * 100 + mana * 10 + current;
}
