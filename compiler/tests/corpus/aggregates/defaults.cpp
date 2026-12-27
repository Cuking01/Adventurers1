struct Skill {
    int level = 2;
    int cost = 5 * level;
    int cooldown = cost + 1;
};

int main() {
    Skill normal;
    Skill upgraded{4};
    Skill cheap{3, 1};
    return normal.cost * 10000 + upgraded.cooldown * 100 + cheap.cooldown;
}
