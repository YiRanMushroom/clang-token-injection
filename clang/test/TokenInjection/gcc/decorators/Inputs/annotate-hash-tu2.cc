// Second translation unit of annotate-hash-tu.C: names Box<long> only under
// a reference and as the argument of std::hash.
#include "annotate-hash.h"

std::size_t tu2(const Box<long>& b) { return std::hash<Box<long>>{}(b); }
