template <class T> struct Score {
    virtual int read(T n) const { return int(n) + 1; }
};
template <> int Score<int>::read(int n) const {
    return n + 5;
}
int main() {
    Score<int> score;
    Score<int>* p = &score;
    return p->read(3);
}
