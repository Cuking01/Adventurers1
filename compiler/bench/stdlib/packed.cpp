// This is an implementation probe. Never dereference the supplied address.
#include <__adv_tree>
#if OP < 4
unsigned decide(unsigned bits) {
    std::__adv_rb_link node;
    node.links = bits;
#if OP == 0
    return reinterpret_cast<unsigned>(node.left());
#elif OP == 1
    return reinterpret_cast<unsigned>(node.right());
#elif OP == 2
    return reinterpret_cast<unsigned>(node.parent());
#else
    return node.red();
#endif
}
#else
unsigned decide(unsigned bits, unsigned address) {
    std::__adv_rb_link node;
    node.links = bits;
#if OP == 4
    node.set_left(reinterpret_cast<std::__adv_rb_link*>(address));
#elif OP == 5
    node.set_right(reinterpret_cast<std::__adv_rb_link*>(address));
#elif OP == 6
    node.set_parent(reinterpret_cast<std::__adv_rb_link*>(address));
#else
    node.paint(address != 0);
#endif
    return node.links;
}
#endif
