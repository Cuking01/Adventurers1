auto sum(auto first, auto second) { return first + second; }
template<class To> To cast_to(const auto& a) { return static_cast<To>(a); }
int pick(auto value) { return int(value) + 2; }
int pick(int value) { return value * 3; }
int read(const auto* from) { return cast_to<int>(*from); }
void add(auto& target, auto delta) { target += delta; }
int main() {
    double score = sum(3, 0.5);
    add(score, 4);
    int (*f)(const int&) = cast_to<int>;
    return read(&score) + pick(3) + pick(3.5) + cast_to<int>(score * 2) + f(4);
}
