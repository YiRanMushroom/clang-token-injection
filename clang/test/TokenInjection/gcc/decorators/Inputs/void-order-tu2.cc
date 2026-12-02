// Second translation unit of void-order-tu.C: never names Box<long> as a
// type itself except as the argument of std::hash.
#include "void-order-tu.h"

std::size_t tu2(const Box<long>& b) { return std::hash<Box<long>>{}(b) + hash_of(b); }
