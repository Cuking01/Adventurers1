#ifndef TEST_CONFIG_HPP
#define TEST_CONFIG_HPP
#define TARGETS 4
#define BONUS(x) ((x) * (x))
#if defined(TARGETS) && TARGETS > 3
int initial() { return BONUS(3) + TARGETS; }
#else
#error unexpected configuration
#endif
#endif
