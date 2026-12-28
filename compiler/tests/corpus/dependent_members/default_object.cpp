struct Config {
    int K = 7;
};
Config config;
Config* settings = &config;
struct Policy {
    template <int K> int score(int v = settings->K + K);
};
template <int U> int Policy::score(int x) {
    return x;
}

int main() {
    return Policy{}.score<4>();
}
