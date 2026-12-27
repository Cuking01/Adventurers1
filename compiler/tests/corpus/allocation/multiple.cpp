#include <new>
int trace = 0;
struct Config {
    int id = 2;
    ~Config() { trace = trace * 10 + id; }
};
struct Ability {
    virtual int cost() const = 0;
    virtual ~Ability() { trace = trace * 10 + 3; }
};
struct Skill : Config, Ability {
    int cost() const override { return id + 4; }
    ~Skill() override { trace = trace * 10 + 1; }
};

int main() {
    Ability* current = new Skill;
    int value = current->cost();
    delete current;
#ifdef __ADVCC__
    if (__adv_heap::available() != ADVCC_HEAP_CELLS - 2) return -1;
#endif
    return value * 1000 + trace;
}
