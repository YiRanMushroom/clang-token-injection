// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s \
// RUN:   -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// Reflections of every operand kind as template arguments: the identity of a
// specialization follows reflection equality.

using info = decltype(^^int);

template <info R> struct S { static constexpr info value = R; };

extern int x;
int x;
int y;
namespace N {
void f();
void f();
enum E { e1, e2 };
struct C { int m; int n; static int s; };
template <class T> struct CT {};
template <class T> concept Co = true;
namespace Inner {}
}
namespace NA = N;
int arr[2];
auto [b1, b2] = arr;

// Redeclarations reflect the same entity.
static_assert(__is_same(S<^^x>, S<^^x>));
static_assert(__is_same(S<^^N::f>, S<^^N::f>));
static_assert(S<^^x>::value == ^^x);

// Distinct entities, and an alias and what it aliases, are distinct.
static_assert(!__is_same(S<^^x>, S<^^y>));
static_assert(!__is_same(S<^^N>, S<^^NA>));
static_assert(!__is_same(S<^^N>, S<^^N::Inner>));
static_assert(!__is_same(S<^^::>, S<^^N>));
static_assert(!__is_same(S<^^N::e1>, S<^^N::e2>));
static_assert(!__is_same(S<^^N::C::m>, S<^^N::C::n>));
static_assert(!__is_same(S<^^N::C::s>, S<^^N::C::m>));
static_assert(!__is_same(S<^^N::CT>, S<^^N::Co>));
static_assert(!__is_same(S<^^b1>, S<^^b2>));
static_assert(!__is_same(S<^^N::C>, S<^^N::CT>));

// Explicit specialization selected by reflection equality.
template <info R> struct Kind { static constexpr int value = 0; };
template <> struct Kind<^^x> { static constexpr int value = 1; };
template <> struct Kind<^^N::CT> { static constexpr int value = 2; };
static_assert(Kind<^^x>::value == 1);
static_assert(Kind<^^N::CT>::value == 2);
static_assert(Kind<^^y>::value == 0);
static_assert(Kind<^^N>::value == 0);

// Dependent reflections in redeclarations of function templates denote the
// same template (an ambiguous call would mean two templates).
template <template <class> class TT> int tt(S<^^TT>);
template <template <class> class TT> int tt(S<^^TT>) { return 1; }
int tt_call = tt<N::CT>(S<^^N::CT>{});

struct HasS { static int s; };
template <class T> int dep(S<^^T::s>);
template <class T> int dep(S<^^T::s>) { return 2; }
int dep_call = dep<HasS>(S<^^HasS::s>{});

template <class T> int dep_type(S<^^T>);
template <class T> int dep_type(S<^^T>) { return 3; }
int dep_type_call = dep_type<int>(S<^^int>{});

// Deduction from a reflection template argument.
template <info R> constexpr info deduce(S<R>) { return R; }
static_assert(deduce(S<^^N::e2>{}) == ^^N::e2);
static_assert(deduce(S<^^NA>{}) == ^^NA);
