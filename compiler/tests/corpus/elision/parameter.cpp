struct Grant {
    int points;
    Grant(int n) : points(n) {}
    Grant(const Grant&) = delete;
    Grant(Grant&& other) : points(other.points + 1) { other.points = 0; }
};

Grant finish(Grant pending) {
    pending.points *= 2;
    // A by-value function parameter cannot be an NRVO source.
    return pending;
}

int main() {
    Grant result = finish(Grant(4));
    return result.points;
}
