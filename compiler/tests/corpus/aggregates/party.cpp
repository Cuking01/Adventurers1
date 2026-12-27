struct Unit {
    int hp;
    int armor = 4;
};

struct Party {
    Unit team[3];
    int turn = 1;
};

int main() {
    Party initial{{{26, 1}, {50}}};
    Party copy = initial;
    copy.team[1].hp -= 8;
    copy.team[2] = initial.team[0];
    return initial.team[1].hp * 10000 + copy.team[1].hp * 100
         + copy.team[2].hp + initial.team[2].hp + initial.team[2].armor + copy.turn;
}
