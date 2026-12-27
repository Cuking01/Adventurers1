#pragma once

#ifdef __ADVCC__
#include <new>
#else
// Exercise the same allocator with the host compiler's unsigned cell size.
#include "../../../stdlib/new"
#endif
