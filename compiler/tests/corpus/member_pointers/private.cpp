class Vault {
    int first = 13, second = 9;

  public:
    using Key = int Vault::*;
    static Key choose(bool even) { return even ? &Vault::second : &Vault::first; }
};
int main() {
    Vault v;
    auto key = Vault::choose(true);
    v.*key += v.*Vault::choose(false);
    return v.*key;
}
