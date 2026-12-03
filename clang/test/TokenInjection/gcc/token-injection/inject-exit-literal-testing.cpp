// Converted from gcc/testsuite/g++.dg/token-injection/inject-exit-literal-testing.C by dg2lit.py
// XFAIL: *
// clang: interpolating a local, \(x) binds __interp(_Tp&&) to it, an odr-use the consteval block cannot capture (FIX-INTERP-ODR-CAPTURE).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §2.3 — M3 exit: literal testing — tokenize suffixed literals, display_string_of the calls, queue test statements into main
// Adapted from the paper (example by Peter Dimov):
//  - the paper compares `v __uwb` (unsigned _BitInt) against `v ull`.  GCC's
//    C++ front end has no _BitInt, so the two suffixes here are `ul` and
//    `ull`, with one overload of popcount per type; the `unsigned long`
//    overload carries the paper's deliberate bug (32-bit __builtin_popcount on
//    a 64-bit chunk).  Hence lp64 only.
//  - std::print to stderr is replaced by counters.
// As in the paper, the generated tests are expected to FAIL (s_errors != 0):
// that is what shows they were generated and run.
// Needs tokenize / display_string_of from M2.

#include <meta>
#include <ranges>
#include <cstdint>
#include <string_view>

constexpr std::uint64_t splitmix64( std::uint64_t z )
{
    z ^= z >> 30;
    z *= 0xbf58476d1ce4e5b9ull;
    z ^= z >> 27;
    z *= 0x94d049bb133111ebull;
    z ^= z >> 31;
    return z;
}

static int s_errors;
static int s_tests;
static bool s_text_ok = true;

template<class T1, class T2>
void test( char const* q1, char const* q2, T1 const& t1, T2 const& t2 )
{
    ++s_tests;
    // TODO(api): display_string_of's exact spacing is shown only by example
    // ("popcount(6238072747940578789__uwb)"); only prefix and suffix are checked.
    std::string_view s1 = q1, s2 = q2;
    if( !s1.starts_with( "popcount" ) || !s1.ends_with( ")" ) ) s_text_ok = false;
    if( !s2.starts_with( "popcount" ) || s2.find( "ull" ) == s2.npos ) s_text_ok = false;
    if( !(t1 == t2) )
    {
        ++s_errors;
    }
}

// deliberately wrong, as popcount<N> is in the paper
int popcount( unsigned long v )
{
    return __builtin_popcount( static_cast<std::uint64_t>( v ) );
}

int popcount( unsigned long long v )
{
    return __builtin_popcountll( v );
}

int main()
{
    constexpr auto fn = ^^{ popcount };

    consteval
    {
        for( auto v: std::views::iota( 0, 5 ) | std::views::transform( splitmix64 ) )
        {
            auto t1 = std::meta::tokenize( v, "ul" );
            auto q1 = ^^{ \(fn)(\(t1)) };

            auto t2 = std::meta::tokenize( v, "ull" );
            auto q2 = ^^{ \(fn)(\(t2)) };

            queue_injection( ^^{ test( \(display_string_of(q1)), \(display_string_of(q2)), \(q1), \(q2) ); } );
        }
    }

    if( s_tests != 5 ) __builtin_abort();      // five statements were injected and ran
    if( !s_text_ok ) __builtin_abort();
    if( s_errors == 0 ) __builtin_abort();     // the generated tests catch the bug
    if( s_errors == 5 ) __builtin_abort();     // splitmix64(0) == 0: that one passes
}
