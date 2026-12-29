enum Priority : unsigned;
Priority promote(Priority next);
enum Priority : unsigned { low = 12, high = 30 };
enum Priority : unsigned;
Priority promote(Priority next) {
    return next == low ? high : next;
}

int main() {
    enum Priority value = low;
    return promote(value) + Priority::low;
}
