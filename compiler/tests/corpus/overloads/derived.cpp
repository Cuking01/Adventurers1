struct A {};
struct B : A {};
struct C : B {};
int choose(A*) { return 1; }
int choose(B*) { return 2; }
int choose(bool) { return 3; }
int choose(void*) { return 4; }
int choose(const A&) { return 5; }
int choose(const B&) { return 6; }
int main() {
    C value;
    return choose(&value) * 10 + choose(value);
}
