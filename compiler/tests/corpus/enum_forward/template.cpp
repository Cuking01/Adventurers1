template <class T> struct Record {
    enum class Code;
    Code code;
    enum class Code { good = sizeof(T) == sizeof(int) ? 7 : 3 };
};
using Attack = Record<int>;
using Skill = Record<const int>;
int score(Attack::Code code) {
    return int(code) * 4;
}
int score(Skill::Code code) {
    return int(code) * 2;
}
int main() {
    return score(Attack::Code::good) + score(Skill::Code::good);
}
