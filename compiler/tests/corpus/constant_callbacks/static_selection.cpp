using Rule = int (&)(int);
struct Job {
    static constexpr int apply(int n) { return n * 3; }
    static constexpr int apply(double n) { return static_cast<int>(n) + 5; }
};
int main() {
    Job job{};
    Rule first = job.apply;
    int (&second)(double) = job.apply;
    return first(5) + second(3.0);
}
