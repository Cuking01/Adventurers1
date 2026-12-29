// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx1z-lambda-star-this.cpp, test_star_this.
struct Target {
    int score;
    auto edit() {
        return [*this](auto amount) mutable {
            score += amount;
            return [this](int cost) { return score -= cost; };
        };
    }
};
int main() {
    Target target{12};
    auto change = target.edit();
    target.score = 20;
    auto spend = change(3);
    int first = spend(2);
    int second = spend(4);
    return target.score + first + second;
}
