struct Shield {
    int armor;
};

int access(int&) { return 1; }
int access(const int&) { return 2; }

int main() {
    const Shield shield{7};
    const Shield* ptr = &shield;
    decltype(shield.armor) boosted = shield.armor;
    decltype(ptr->armor) cost = 2;
    decltype((shield.armor)) base = shield.armor;
    boosted += cost;
    if (&base != &shield.armor) return -1;
    return access(boosted) * 1000 + access(base) * 100 + boosted * 10 + base;
}
