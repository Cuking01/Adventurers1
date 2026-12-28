struct Profile {
    using Weight = int;
    struct Value {
        int n;
        operator Weight() const;
    };
};
Profile::Value::operator Weight() const {
    return n + 2;
}
int main() {
    return Profile::Value{5};
}
