#include "types.h"

std::any store(int value) { return Record{value}; }
std::function<int(int)> callback(int value) { return Record{value}; }
