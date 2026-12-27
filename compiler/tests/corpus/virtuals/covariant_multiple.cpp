struct Live {
    int hp = 40;
    virtual Live* locate(int cost) = 0;
};
struct Ready {
    int energy = 2;
    virtual Ready* locate(int cost) = 0;
};
struct Both : Live, Ready {
    Both* locate(int cost) override { return energy >= cost ? this : nullptr; }
};
int main() {
    Both b;
    Live* left = &b;
    Ready* right = &b;
    Live* (Live::*get)(int) = &Live::locate;
    Ready* (Ready::*act)(int) = &Ready::locate;
    if ((left->*get)(3) || (right->*act)(5)) return -1;
    if ((left->*get)(2) != left || (right->*act)(1) != right) return -2;
    return 10 * (left->*get)(0)->hp + (right->*act)(0)->energy;
}
