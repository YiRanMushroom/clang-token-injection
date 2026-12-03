// The freeze of completed classes (SemaOpenEntity.h): the definition data of
// a class that was open does not change after its completion, except for the
// bits that Sema updates when it declares an implicit special member lazily.
// Each class here gets its implicit special members declared after its
// completion, some deleted or constexpr through overload resolution; the
// check at the end of the translation unit accepts them.

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -triple x86_64-linux-gnu -emit-llvm -o /dev/null %s
// expected-no-diagnostics

// Trivial, declared on first use.
struct Plain {
  int i;
  static_assert(__builtin_ti_test_parse_members((Plain *)0, "int j = 2;"));
};
constexpr Plain P1{};
constexpr Plain P2 = P1;
static_assert(P2.j == 2);
static_assert(__is_trivially_copyable(Plain));

// Deleted through overload resolution: a variant member with non-trivial
// copy operations, a member whose move is ambiguous, a member with a
// private destructor.
struct NonTrivialCopy {
  NonTrivialCopy(const NonTrivialCopy &) {}
  NonTrivialCopy &operator=(const NonTrivialCopy &) { return *this; }
};
struct WithVariant {
  union {
    NonTrivialCopy n;
  };
  static_assert(__builtin_ti_test_parse_members((WithVariant *)0, "int k;"));
};
static_assert(!__is_constructible(WithVariant, const WithVariant &));
static_assert(!__is_constructible(WithVariant, WithVariant &&));
static_assert(!__is_assignable(WithVariant &, const WithVariant &));

struct AmbiguousMove {
  AmbiguousMove();
  AmbiguousMove(AmbiguousMove &&, int = 0);
  AmbiguousMove(AmbiguousMove &&, char = 0);
};
struct HasAmbiguousMove {
  AmbiguousMove m;
  static_assert(
      __builtin_ti_test_parse_members((HasAmbiguousMove *)0, "int k;"));
};
static_assert(!__is_constructible(HasAmbiguousMove, HasAmbiguousMove &&));

class PrivateDtor {
  ~PrivateDtor();
};
struct HasPrivateDtor {
  PrivateDtor p;
  static_assert(__builtin_ti_test_parse_members((HasPrivateDtor *)0, "int k;"));
};
static_assert(!__is_destructible(HasPrivateDtor));

// A constexpr default constructor, declared on first use, and a defaulted
// destructor.
struct Literal {
  int i = 1;
  static_assert(__builtin_ti_test_parse_members((Literal *)0, "int j = 3;"));
};
constexpr Literal L;
static_assert(L.i + L.j == 4);
static_assert(__is_trivially_destructible(Literal));

// Specializations, with members injected into them.
template <class T> struct Box {
  T t{};
  static_assert(__builtin_ti_test_parse_members((Box *)0, "int extra = 5;"));
};
constexpr Box<int> B1;
constexpr Box<int> B2 = B1;
static_assert(B2.extra == 5);
Box<WithVariant> *BV;
static_assert(!__is_constructible(Box<WithVariant>, const Box<WithVariant> &));
static_assert(!__is_destructible(Box<HasPrivateDtor>));

void use() {
  Plain a, b;
  a = b;
  a = static_cast<Plain &&>(b);
  Box<long> c, d = c;
  c = d;
}
