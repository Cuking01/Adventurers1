template<class T> T adjust(T n) { return n + 5; }
struct Skill {
    static int fee(double n) { return int(n) + 77; }
    static int fee(int n) { return n * 2; }
};
using Cost = int(*)(int);
int both(Cost f, Cost g) { return f(2) + g(3); }
int main() {
    Cost f = adjust;
    Cost g = &adjust<int>;
    return f(4) * 1000 + g(2) * 100 + both(adjust, Skill::fee);
}
