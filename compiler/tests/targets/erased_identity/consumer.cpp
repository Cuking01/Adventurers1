#include "types.h"

int main() {
    auto item = store(11);
    auto fn = callback(31);
    if (item.type() != typeid(Record) || fn.target_type() != typeid(Record)) return -1;
    auto p = std::any_cast<Record>(&item);
    auto q = fn.target<Record>();
    if (!p || !q || q->n != 31) return -2;
    return fn(p->n);
}
