using U = unsigned long long;
using Callback = U (*)(U, U);
struct Pair {
    U first, second;
};

U* saved;
U update(U address, U delta) {
    U* p = reinterpret_cast<U*>(address);
    U old = *p;
    *p = old * 3 + delta;
    return old;
}

U recurse(U address, U depth) {
    if (!depth) return update(address, 11);
    U prior = recurse(address, depth - 1);
    *saved ^= prior + depth;
    return prior + *saved;
}

U probe(U flags) {
    U scalar = flags + 1;
    U table[2] = {flags + 2, flags + 3};
    Pair pair{flags + 4, flags + 5};
    U* which = flags & 1 ? &scalar : flags & 2 ? &pair.second : &table[(flags >> 2) & 1];
    saved = which;
    U raw = reinterpret_cast<U>(which);
    Callback call = flags & 8 ? recurse : update;
    U old = call(raw, flags & 3);
    U actual = *saved;
    saved = nullptr;
    return actual ^ (scalar + table[0] * 5 + table[1] * 7 + pair.second * 11 + old);
}

int main() {
    U hash = 0;
    for (U flags = 0; flags < 16; ++flags)
        hash = hash * 31 + probe(flags);
    return int(hash & 65535ULL);
}
