#pragma once
#include <cstdint>
#if defined(_MSC_VER) && !defined(__clang__)
inline int __builtin_popcountll(uint64_t x) { int n=0; while(x){x&=x-1;++n;} return n; }
inline int __builtin_popcount(unsigned x) {return __builtin_popcountll(x);}
inline int __builtin_ctzll(uint64_t x) {int n=0;if(!x)return 64;while(!(x&1)){++n;x>>=1;}return n;}
inline int __builtin_ctz(unsigned x) {return x?__builtin_ctzll(x):32;}
#endif
