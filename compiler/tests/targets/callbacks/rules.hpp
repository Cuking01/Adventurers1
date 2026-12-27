#pragma once
struct Slot {
    int id;
};
struct Energy {
    int bonus;
    constexpr int total(int value) const { return value + bonus; }
};
// The selected method needs an adjustment past the non-empty Slot base.
struct Unit : Slot, Energy {};
using Score = int (Unit::*)(int) const;
using Update = int (*)(int);

template <class T> struct Cell {
    T action;
};
template <template <class> class Box> struct Rules {
    Box<Score> score;
    Box<Update> update;
    const int* first;
    const int* last;
    const char* name;
};
using Table = Rules<Cell>;
