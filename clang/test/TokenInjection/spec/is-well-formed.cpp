// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 2.7: is_well_formed(tokens) checks the tokens where queue_injection
// would put them, after what the evaluation queued so far; a prefix is fine.

#include <meta>

using std::meta::is_well_formed;
using std::meta::queue_injection;

// The tokens of a bool.
consteval std::meta::token_sequence tf(bool v) { return v ? ^^{ true } : ^^{ false }; }

// The examples of 2.7.
consteval {
  bool a = is_well_formed(^^{ int n = 1 });              // true: a ; may follow
  bool b = is_well_formed(^^{ int n = 1; });             // true
  bool c = is_well_formed(^^{ });                        // true
  bool d = is_well_formed(^^{ 1 + 2 });                  // false
  bool e = is_well_formed(^^{ int n = ) });              // false
  bool f = is_well_formed(^^{ int n = "no"; });          // false
  queue_injection(^^{ int m = 1; });
  bool g = is_well_formed(^^{ int m = 2; });             // false: m is queued
  bool h = is_well_formed(^^{ struct S { int v; }; });   // true
  queue_injection(^^{
    static_assert(\(tf(a)) && \(tf(b)) && \(tf(c)) && !\(tf(d)) && !\(tf(e)) && !\(tf(f)) && !\(tf(g)) && \(tf(h)));
  });
}
// Nothing the checks declared exists: n and S can be declared now.
int n = 0;
struct S { double d; };
int use_m() { return m; }

int glad_glClear;
consteval bool is_constant(std::meta::token_sequence value) {
  return is_well_formed(^^{ constexpr auto probe_ = ( \(value) ); });
}
consteval {
  bool x = is_constant(^^{ 0x0004 });                    // true
  bool y = is_constant(^^{ });                           // false
  bool z = is_constant(^^{ glad_glClear });              // false
  queue_injection(^^{ static_assert(\(tf(x)) && !\(tf(y)) && !\(tf(z))); });
}
int probe_ = 0;

// Errors that later tokens could still avoid are not counted.
void g(int);
consteval {
  bool open_class = is_well_formed(std::meta::tokenize("struct Open { int v;"));
  bool adl_call = is_well_formed(^^{ int r = undeclared_f });
  bool undeclared = is_well_formed(^^{ int r = undeclared_f + 1; });
  bool redefined = is_well_formed(^^{ int n; });
  bool redeclared = is_well_formed(^^{ void g(int); });
  queue_injection(^^{
    static_assert(\(tf(open_class)) && \(tf(adl_call)) && !\(tf(undeclared)) && !\(tf(redefined)) && \(tf(redeclared)));
  });
}

// A withdrawn redeclaration leaves the chain: a later redeclaration follows
// the declaration before it, not the withdrawn one's default argument.
constexpr int wd(int a) { return a; }
consteval {
  if (!is_well_formed(^^{ constexpr int wd(int a = 1); }))
    throw "wd";
}
constexpr int wd(int a = 2);
static_assert(wd() == 2);
template <class T> struct WT;
consteval {
  if (!is_well_formed(^^{ template <class T = int> struct WT; }))
    throw "WT";
}
template <class T = long> struct WT { using type = T; };
static_assert(sizeof(WT<>::type) == sizeof(long));
extern int wv;
consteval {
  if (!is_well_formed(^^{ extern int wv; }))
    throw "wv";
}
int wv = 3;
int wv_use() { return wv; }

// A declarator at the cut-off: an initializer or a parameter list may follow.
struct Abs { virtual void f() = 0; };
consteval {
  bool k = is_well_formed(^^{ const int k });            // = 1; may follow
  bool k2 = is_well_formed(^^{ const int k; });
  bool arr = is_well_formed(^^{ int arr[] });            // = {1}; may follow
  bool av = is_well_formed(^^{ auto av });
  bool abs = is_well_formed(^^{ Abs ab });              // (); may follow
  bool abs2 = is_well_formed(^^{ Abs ab; });
  queue_injection(^^{
    static_assert(\(tf(k)) && !\(tf(k2)) && \(tf(arr)) && \(tf(av)) && \(tf(abs)) && !\(tf(abs2)));
  });
}

// The redeclaration of g was taken out again; g is found as before.
void use_g() { g(1); }

// A consteval block in the tokens runs: an exception that escapes it is an
// error; what it queues is dropped.
consteval {
  bool throws = is_well_formed(^^{ consteval { throw 1; } });
  bool queues = is_well_formed(^^{ consteval { queue_injection(^^{ int q; }); } });
  queue_injection(^^{ static_assert(!\(tf(throws)) && \(tf(queues))); });
}
int q = 0;

// In a class being defined: members, after the members so far.
struct C {
  int x;
  consteval {
    bool ok = is_well_formed(^^{ int y; });
    bool bad = is_well_formed(^^{ int x; });
    queue_injection(^^{ static constexpr bool r1 = \(tf(ok)), r2 = \(tf(bad)); });
  }
};
static_assert(C::r1 && !C::r2 && sizeof(C) == sizeof(int));

// A member declarator at the cut-off: a parameter list, an initializer or a
// bit-field width may follow.
struct CM {
  consteval {
    bool abs = is_well_formed(^^{ Abs ab });             // (); may follow
    bool abs2 = is_well_formed(^^{ Abs ab; });
    bool list = is_well_formed(^^{ int d, e });
    bool list2 = is_well_formed(^^{ int f, Abs g; });
    bool bits = is_well_formed(^^{ int h : 3 });
    queue_injection(^^{ static constexpr bool r = \(tf(abs)) && !\(tf(abs2)) &&
                        \(tf(list)) && !\(tf(list2)) && \(tf(bits)); });
  }
};
static_assert(CM::r);

// At an instantiation of a function template: the locals before the block.
template <class T> int tfn() {
  T local = 0;
  consteval {
    if (!is_well_formed(^^{ T copy = local; }) || is_well_formed(^^{ T copy = nolocal; }))
      throw 1;
  }
  return local;
}
int tfn_use = tfn<int>();

// In a decorator of a local class: in its block (spec 9.2), with the locals.
consteval std::meta::decorator_result in_block(std::meta::info) {
  if (!is_well_formed(^^{ int copy = local; }) || is_well_formed(^^{ int copy = nolocal; }))
    throw 1;
  return std::meta::define_outside(^^{ });
}
void lfn() {
  int local = 3;
  @in_block struct L { };
  (void)local;
}

// In a function: statements, with the locals in scope.
void fn() {
  int local = 0;
  consteval {
    bool a = is_well_formed(^^{ local = 1; });
    bool b = is_well_formed(^^{ int local; });
    bool c = is_well_formed(^^{ int fresh = local; });
    queue_injection(^^{ static_assert(\(tf(a)) && !\(tf(b)) && \(tf(c))); });
  }
  int fresh = 1;
  (void)fresh;
}

// In a decorator: where define_outside (queue_injection(tokens)) puts them.
consteval std::meta::decorator_result probe(std::meta::info c) {
  bool make = is_well_formed(^^{ \(c) make_W(); });
  bool again = is_well_formed(^^{ struct W { }; });
  return std::meta::define_outside(
      ^^{ constexpr bool probe_make = \(tf(make)), probe_again = \(tf(again)); });
}
@probe struct W { };
static_assert(probe_make && !probe_again);
W make_W();

// An error inside a template instantiation is an error of the program.
template <class T> constexpr int bad() { return T::nope; } // expected-error {{cannot be used prior to '::'}}
consteval {
  bool i = is_well_formed(^^{ constexpr int z = bad<int>(); });
  (void)i;
}

// In a class being defined, the complete-class contexts of the tokens are
// checked too: an error counts unless members declared later could remove
// it (a name not declared yet, the class still incomplete, an overload set
// that may grow, the class and its members).
struct CL {
  consteval {
    if (std::meta::is_well_formed(^^{ int f() { return "no"; } })) throw 1;
    if (!std::meta::is_well_formed(^^{ int g() { return later; } })) throw 2;
    if (!std::meta::is_well_formed(^^{ int h() { return sizeof(CL); } })) throw 3;
    if (!std::meta::is_well_formed(^^{ int k() { return over(1); } })) throw 4;
    if (!std::meta::is_well_formed(^^{ int m() { return 1; } })) throw 5;
    if (std::meta::is_well_formed(^^{ int d = "no"; })) throw 6;
    if (!std::meta::is_well_formed(^^{ int e = later2; })) throw 7;
    if (!std::meta::is_well_formed(^^{ int n() { CL a; return a.zz; } })) throw 8;
  }
  int later = 1, later2 = 2, zz = 3;
  int over(int) { return 0; }
};
