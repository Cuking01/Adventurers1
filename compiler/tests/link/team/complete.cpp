#include "policy.hpp"
// Board and team each own a file-local turns counter in the multi-file build.
#define turns boardTurns
#include "board.cpp"
#undef turns
#define WORKER first
#include "worker.cpp"
#undef WORKER
#define WORKER second
#include "worker.cpp"
#undef WORKER
#include "team.cpp"
