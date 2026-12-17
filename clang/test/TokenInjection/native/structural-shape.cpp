// recon/spec/behavior.md 4.2, 16: whether a class crosses member by member
// is decided by the compiler's rule on the class itself (literal; bases
// public, not virtual; members public, not mutable, no rvalue reference),
// the same for the program and the native side; native_query.h asks it with
// __builtin_ti_native_ref(6, (T *)nullptr). The types of the bases and
// members are not looked at there.

// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s
// expected-no-diagnostics

#define SHAPE(T) __builtin_ti_native_ref(6, (T *)nullptr)

struct Plain { int a; double b; };
struct Base { int x; };
struct Derived : Base { int y; };
struct PrivateMember { private: int a; };
struct ProtectedBase : protected Base {};
struct VirtualBase : virtual Base {};
struct Mutable { mutable int a; };
struct RRef { int &&r; };
struct NotLiteral { int a; ~NotLiteral() {} };
struct PointerMember { int *p; }; // the member's type is not looked at
union U { int a; float b; };

static_assert(SHAPE(Plain));
static_assert(SHAPE(Derived));
static_assert(SHAPE(PointerMember));
static_assert(SHAPE(U));
static_assert(!SHAPE(PrivateMember));
static_assert(!SHAPE(ProtectedBase));
static_assert(!SHAPE(VirtualBase));
static_assert(!SHAPE(Mutable));
static_assert(!SHAPE(RRef));
static_assert(!SHAPE(NotLiteral));
static_assert(!SHAPE(int));

template <class T> constexpr bool shape = SHAPE(T);
static_assert(shape<Plain> && !shape<Mutable>);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -verify %s
