// Advance only after a successful assignment. Disabled medics keep their slots.
unsigned nextMedic(unsigned ready) {
    static unsigned cursor;
    constexpr unsigned medics = 3;
    for (unsigned offset = 0; offset < medics; ++offset) {
        unsigned slot = (cursor + offset) % medics;
        if (ready & (1u << slot)) {
            cursor = (slot + 1) % medics;
            return slot + 1;
        }
    }
    return 0;
}
