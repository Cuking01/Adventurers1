struct [[nodiscard]] Outcome {
    int amount;
    [[nodiscard]] int result() const;
    [[deprecated("call result")]] int old() const { return result(); }
};
int Outcome::result() const { return amount; }
enum class [[nodiscard]] State { idle, done };

[[nodiscard]] Outcome pick(int amount);
Outcome pick(int amount) { return {amount}; }
[[nodiscard]] State state([[maybe_unused]] int context) { return State::done; }

int main() {
    auto item = pick(41);
    [[maybe_unused]] auto ignored = item.result();
    (void)pick(0);
    return item.result() + (state(0) == State::done);
}
