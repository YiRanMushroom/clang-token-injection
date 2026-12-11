// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// members_of of a namespace lists, in declaration order, also the members all
// of whose declarations lie outside the blocks of the namespace: a class first
// declared by an elaborated-type-specifier in a parameter of a member function
// of a class defined with a qualified name, and a friend function defined
// later with a qualified name. A function or class declared only as a friend
// is not a member that members_of lists. (As the GCC fork.)

using info = decltype(^^int);
using size_t = __SIZE_TYPE__;

consteval size_t count(info r) {
  return __builtin_meta_members_gather(nullptr, 0, r, 0, info{}, info{});
}
// The position of x in members_of(r), or count(r) if it is not there.
consteval size_t idx(info r, info x) {
  size_t n = count(r);
  info *p = new info[n];
  (void)__builtin_meta_members_gather(p, n, r, 0, info{}, info{});
  size_t i = 0;
  while (i < n && p[i] != x)
    ++i;
  delete[] p;
  return i;
}

namespace NS1 { struct A; }
struct NS1::A { static void f(class C *); };
static_assert(count(^^NS1) == 2);
static_assert(idx(^^NS1, ^^NS1::C) == 1);

namespace NS2 { namespace Inner { struct S { friend void f(); }; } void Inner::f() {} }
static_assert(count(^^NS2) == 1);
static_assert(count(^^NS2::Inner) == 2);

namespace NS3 { struct S { friend void g(); friend struct F; }; }
static_assert(count(^^NS3) == 1);

namespace NS4 { struct X; struct Y; }
struct NS4::X { void f(struct Z *); };
namespace NS4 { int after; }
static_assert(idx(^^NS4, ^^NS4::X) == 0);
static_assert(idx(^^NS4, ^^NS4::Y) == 1);
static_assert(idx(^^NS4, ^^NS4::Z) == 2);
static_assert(idx(^^NS4, ^^NS4::after) == 3);
static_assert(count(^^NS4) == 4);

namespace NS5 { inline namespace I { int a; } int b; }
static_assert(count(^^NS5) == 2);

namespace NS7 { struct S { friend void h(); }; void h(); }
static_assert(count(^^NS7) == 2);

namespace NS8 { struct G { void f(struct GZ *); }; }
namespace NS8 { int z; }
static_assert(idx(^^NS8, ^^NS8::GZ) == 1);
static_assert(idx(^^NS8, ^^NS8::z) == 2);

// A namespace reopened later, also with empty bodies before and after: the
// members of all its blocks (FIX-R4-MEMBERS-REOPENED).
namespace RA { int x; namespace RB { int y; } }
namespace RA { namespace RB { } }
namespace RA { namespace RB { int z; } }
namespace RA { namespace RB { } }
static_assert(count(^^RA::RB) == 2);
static_assert(count(^^RA) == 2);
namespace RC {} namespace RC { int q; } namespace RC {}
static_assert(count(^^RC) == 1);

// A block that begins with declarations belonging elsewhere (an out-of-line
// member definition, an explicit specialization of a member): the blocks
// before it are still listed (libstdc++'s .tcc files open namespace std so).
namespace RD { int a; template <class T> struct V { void f(); }; }
namespace RD { template <class T> void V<T>::f() {} int b; }
namespace RD { template <> void V<int>::f() {} }
namespace RD { struct W { void g(); }; }
namespace RD { void W::g() {} }
static_assert(count(^^RD) == 4);
static_assert(idx(^^RD, ^^RD::a) == 0);
static_assert(idx(^^RD, ^^RD::V) == 1);
static_assert(idx(^^RD, ^^RD::b) == 2);
static_assert(idx(^^RD, ^^RD::W) == 3);
