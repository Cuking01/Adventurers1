struct Owner {
    int n = 2;
    int extra = 4;
    int run() {
        auto use = [=, *this]() mutable {
            auto save = [*this] { return n + extra; };
            auto update = [this] { return this->n += extra; };
            int result = update();
            return 10 * result + save();
        };
        n = 8;
        int result = use();
        return result * 10 + n;
    }
};

int main() {
    Owner owner;
    return owner.run();
}
