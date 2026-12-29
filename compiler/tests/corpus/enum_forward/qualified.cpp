namespace Test {
constexpr int base = 39;
enum Rank : int;
enum class Result;
int sum(Rank, Result);
} // namespace Test
enum Test::Rank : int { score = base };
enum class Test::Result { bonus = 3 };
namespace Test {
int sum(Rank v, Result r) {
    return v + int(r);
}
} // namespace Test
int main() {
    return Test::sum(Test::score, Test::Result::bonus);
}
