int adjust() {
    static int n = 18;
    int bias = 1;
    typedef struct Update {
        int bias;
        int run() const {
            n += bias;
            return n;
        }
    } Rating, *RatingPtr;
    Rating score{bias + 1};
    RatingPtr ptr = &score;
    return ptr->run();
}
int main() {
    int first = adjust();
    return first + adjust();
}
