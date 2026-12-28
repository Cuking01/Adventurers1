#pragma once
// Native std::expected constrains some operations to nonthrowing constructors.
#ifdef __ADVCC__
#define NATIVE_NOEXCEPT
#else
#define NATIVE_NOEXCEPT noexcept
#endif
