// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// The function parameter builtins (R8, P3096 in [meta.reflection.queries]):
// parameters_of (query 7 of the native gather, clang::meta::MemberQuery),
// is_function_parameter, is_explicit_object_parameter, has_default_argument,
// return_type_of, variable_of; with type_of and has_identifier of parameters.
// The same facts, written with <meta>, hold with the GCC fork
// (/opt/clang-ti/scratch/w4/params-gcc.cpp).

#include <meta>

using info = decltype(^^int);
using size_t = __SIZE_TYPE__;

constexpr unsigned Params = 7;

// The two calls <meta> makes: the count, then the reflections.
consteval size_t count(info r) {
  return __builtin_meta_members_gather(nullptr, 0, r, Params, info{}, info{});
}
consteval info param(info r, size_t i) {
  size_t n = count(r);
  info *p = new info[n];
  (void)__builtin_meta_members_gather(p, n, r, Params, info{}, info{});
  info x = p[i];
  delete[] p;
  return x;
}

using I = int;

void f(int a, const char *b, I c);
I g();
void noparams();
void vararg(int, ...);

// parameters_of a function: its parameters, in order.
static_assert(count(^^f) == 3);
static_assert(count(^^noparams) == 0);
static_assert(count(^^vararg) == 1);
static_assert(__builtin_meta_is_function_parameter(param(^^f, 0)));
static_assert(param(^^f, 0) == param(^^f, 0));
static_assert(param(^^f, 0) != param(^^f, 1));
static_assert(__builtin_meta_type_of(param(^^f, 0)) == ^^int);
static_assert(__builtin_meta_type_of(param(^^f, 1)) == ^^const char *);
static_assert(__builtin_meta_type_of(param(^^f, 2)) == ^^int);

// One reflection per parameter, whatever the declaration.
void f(int x, const char *y, I z);
static_assert(param(^^f, 0) == param(^^f, 0));
static_assert(count(^^f) == 3);

// parameters_of a function type: the types of its parameter-type-list,
// adjusted, aliases removed.
static_assert(count(^^void(int, const char *)) == 2);
static_assert(param(^^void(int, const char *), 1) == ^^const char *);
static_assert(param(^^void(I, int[3]), 0) == ^^int);
static_assert(param(^^void(I, int[3]), 1) == ^^int *);
static_assert(param(^^void(const int), 0) == ^^int);
using CI = const int;
static_assert(param(^^void(CI, const int *const), 1) == ^^const int *);
static_assert(param(^^void(const int &), 0) == ^^const int &);
static_assert(count(^^void()) == 0);
using FT = void(long, I);
static_assert(param(^^FT, 1) == ^^int);
static_assert(!__builtin_meta_is_function_parameter(param(^^FT, 0)));

// is_function_parameter.
int var;
static_assert(!__builtin_meta_is_function_parameter(^^f));
static_assert(!__builtin_meta_is_function_parameter(^^int));
static_assert(!__builtin_meta_is_function_parameter(^^var));
static_assert(!__builtin_meta_is_function_parameter(info{}));

// is_explicit_object_parameter.
struct S {
  void m(this S self, int k);
  void n(int k);
  S(int);
  ~S();
};
static_assert(count(^^S::m) == 2);
static_assert(__builtin_meta_is_explicit_object_parameter(param(^^S::m, 0)));
static_assert(!__builtin_meta_is_explicit_object_parameter(param(^^S::m, 1)));
static_assert(count(^^S::n) == 1);
static_assert(!__builtin_meta_is_explicit_object_parameter(param(^^S::n, 0)));
static_assert(!__builtin_meta_is_explicit_object_parameter(^^S::m));
static_assert(!__builtin_meta_is_explicit_object_parameter(^^int));

// has_default_argument: any declaration seen so far; false for anything that
// is not a parameter.
void d(int p, int q = 1);
static_assert(!__builtin_meta_has_default_argument(param(^^d, 0)));
static_assert(__builtin_meta_has_default_argument(param(^^d, 1)));
void d(int p = 0, int q);
static_assert(__builtin_meta_has_default_argument(param(^^d, 0)));
static_assert(!__builtin_meta_has_default_argument(^^d));
static_assert(!__builtin_meta_has_default_argument(^^int));
static_assert(!__builtin_meta_has_default_argument(info{}));

// ... for a specialization, the declarations of the template.
template <class T> void td(T t, int u = 2);
static_assert(count(^^td<long>) == 2);
static_assert(!__builtin_meta_has_default_argument(param(^^td<long>, 0)));
static_assert(__builtin_meta_has_default_argument(param(^^td<long>, 1)));
template <class T> struct TS {
  void tm(int v = 3, int w = 4);
};
static_assert(__builtin_meta_has_default_argument(param(^^TS<int>::tm, 1)));

// has_identifier of a parameter (G1): the declarations must agree.
void named(int, int k2);
static_assert(!__builtin_meta_has_identifier(param(^^named, 0)));
static_assert(__builtin_meta_has_identifier(param(^^named, 1)));
void named(int k1, int k2);
static_assert(__builtin_meta_has_identifier(param(^^named, 0)));
// [meta.reflection.names] 1.8.2: no identifier once two declarations disagree
// (the GCC fork still says true here).
void named(int k1, int other);
static_assert(!__builtin_meta_has_identifier(param(^^named, 1)));

// return_type_of: functions with a type and function types; aliases removed.
static_assert(__builtin_meta_return_type_of(^^f) == ^^void);
static_assert(__builtin_meta_return_type_of(^^g) == ^^int);
static_assert(__builtin_meta_return_type_of(^^int(char)) == ^^int);
static_assert(__builtin_meta_return_type_of(^^const int &(char)) ==
              ^^const int &);
static_assert(__builtin_meta_return_type_of(^^FT) == ^^void);
static_assert(__builtin_meta_return_type_of(^^S::m) == ^^void);
auto deduced() { return 1L; }
static_assert(__builtin_meta_return_type_of(^^deduced) == ^^long);

static_assert(__builtin_meta_return_type_of(^^int) == ^^int); // expected-error {{not an integral constant expression}} \
  // expected-note {{expected a reflection of a function with a type, or a function type, but got a type}}
static_assert(__builtin_meta_return_type_of(param(^^f, 0)) == ^^int); // expected-error {{not an integral constant expression}} \
  // expected-note {{expected a reflection of a function with a type, or a function type, but got a function parameter}}
static_assert(__builtin_meta_return_type_of(^^S::~S) == ^^int); // expected-error {{not an integral constant expression}} \
  // expected-note {{expected a reflection of a function with a type, or a function type, but got a destructor}}

// parameters_of of something else fails.
static_assert(__builtin_meta_members_gather(nullptr, 0, ^^int, Params, info{}, info{})); // expected-error {{not an integral constant expression}} \
  // expected-note {{expected a reflection of a function or a function type, but got a type}}
static_assert(__builtin_meta_members_gather(nullptr, 0, ^^var, Params, info{}, info{})); // expected-error {{not an integral constant expression}} \
  // expected-note {{expected a reflection of a function or a function type, but got a variable}}
static_assert(__builtin_meta_members_gather(nullptr, 0, param(^^f, 0), Params, info{}, info{})); // expected-error {{not an integral constant expression}} \
  // expected-note {{expected a reflection of a function or a function type, but got a function parameter}}

// variable_of: in the body of the function only; the result is the
// parameter variable of the definition (what ^^a reflects there).
int v(int a, int b) {
  static_assert(__builtin_meta_variable_of(param(^^v, 0)) == ^^a);
  static_assert(__builtin_meta_variable_of(param(^^v, 1)) == ^^b);
  static_assert(__builtin_meta_variable_of(param(^^v, 1)) != ^^a);
  {
    // A block scope is still the function's parameter scope.
    static_assert(__builtin_meta_variable_of(param(^^v, 0)) == ^^a);
  }
  // A lambda body is not.
  (void)[] {
    static_assert(__builtin_meta_variable_of(param(^^v, 0)) != info{}); // expected-error {{not an integral constant expression}} \
      // expected-note {{expected a reflection of a parameter of the function whose body contains the point of evaluation}}
  };
  // Nor is another function's parameter.
  static_assert(__builtin_meta_variable_of(param(^^f, 0)) == ^^a); // expected-error {{not an integral constant expression}} \
    // expected-note {{expected a reflection of a parameter of the function whose body contains the point of evaluation}}
  return a + b;
}
// A declaration before the definition gives the same parameters.
int w(int);
int w(int a2) {
  static_assert(__builtin_meta_variable_of(param(^^w, 0)) == ^^a2);
  return a2;
}

static_assert(__builtin_meta_variable_of(param(^^v, 0)) != info{}); // expected-error {{not an integral constant expression}} \
  // expected-note {{expected a reflection of a parameter of the function whose body contains the point of evaluation}}
static_assert(__builtin_meta_variable_of(^^var) != info{}); // expected-error {{not an integral constant expression}} \
  // expected-note {{expected a reflection of a function parameter, but got a variable}}

// The <meta> wrappers (<__meta/params.h>; parameters_of needs <vector>).
static_assert(std::meta::is_function_parameter(param(^^f, 0)));
static_assert(!std::meta::is_function_parameter(^^f));
static_assert(std::meta::is_explicit_object_parameter(param(^^S::m, 0)));
static_assert(std::meta::has_default_argument(param(^^d, 1)));
static_assert(std::meta::return_type_of(^^g) == ^^int);
int u(int a3) {
  static_assert(std::meta::variable_of(param(^^u, 0)) == ^^a3);
  return a3;
}
