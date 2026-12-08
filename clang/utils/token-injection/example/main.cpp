// The program: geo::perimeter runs natively at compile time.
#include <cstdio>
import geo;

constexpr int p = geo::perimeter(2, 4);
static_assert(p == 12);

int main() { std::printf("%d\n", p); }
