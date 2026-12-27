#ifndef ADVCC_LINK_POLICY_HPP
#define ADVCC_LINK_POLICY_HPP
using U = unsigned long long;
using Rate = U (*)(U);
struct Offer {
    U score;
    U* turns;
    U* budget;
    Rate follow;
};

extern U pool[4];
extern U initialBias();
extern U common(U);
#endif
