int count;
namespace rules {
struct Score {
    Score();
    ~Score();
};
} // namespace rules
::rules::Score::Score() {
    count += 2;
}
::rules::Score::~Score() {
    count += 3;
}
int main() {
    { rules::Score score; }
    return count;
}
