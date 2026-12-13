// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// reflect_constant, reflect_object, reflect_function, extract, constant_of and
// object_of from the resource <meta> (G6), without a standard library.

#include <meta>

using std::meta::info;
using std::meta::extract;
using std::meta::reflect_constant;
using std::meta::reflect_object;
using std::meta::reflect_function;
using std::meta::constant_of;
using std::meta::object_of;

struct Pair { int a, b; };
struct NotStructural { private: int x = 0; };
enum E { e1 = 1, e2 = 2 };
struct S {
  int m;
  int bits : 3;
  constexpr int get() const { return m; }
  static constexpr int sget() { return 5; }
};

constexpr int g = 42;
constexpr int arr[3] = {1, 2, 3};
constexpr Pair pair = {3, 4};
constexpr const int &ref = g;
int mut = 1;
void fn();
void fn_noexcept() noexcept;
template <class T> constexpr T twice(T t) { return t + t; }

// reflect_constant: values of scalar types; template parameter objects for
// class types.
static_assert(reflect_constant(42) == reflect_constant(42));
static_assert(reflect_constant(42) != reflect_constant(43));
static_assert(reflect_constant(42) != reflect_constant(42L));
static_assert(reflect_constant(&g) == reflect_constant(&g));
static_assert(reflect_constant(Pair{1, 2}) == reflect_constant(Pair{1, 2}));
static_assert(reflect_constant(Pair{1, 2}) != reflect_constant(Pair{2, 1}));
static_assert(reflect_constant(^^int) != ^^int);
static_assert(extract<int>(reflect_constant(42)) == 42);
static_assert(extract<const int *>(reflect_constant(&g)) == &g);
static_assert(extract<Pair>(reflect_constant(Pair{1, 2})).b == 2);
static_assert(extract<info>(reflect_constant(^^int)) == ^^int);
static_assert(extract<E>(reflect_constant(e2)) == e2);

// reflect_object: objects with static storage duration.
static_assert(reflect_object(g) == reflect_object(g));
static_assert(reflect_object(g) != reflect_constant(42));
static_assert(reflect_object(arr[1]) != reflect_object(arr[2]));
static_assert(&extract<const int &>(reflect_object(g)) == &g);
static_assert(extract<const int &>(reflect_object(arr[2])) == 3);
static_assert(extract<int>(reflect_object(pair.b)) == 4);
// extract-value<T>(constant_of(r)): the reflect_constant_array object, not arr
// (as the GCC fork).
static_assert(extract<const int *>(reflect_object(arr)) != &arr[0]);
static_assert(extract<const int *>(reflect_object(arr))[2] == 3);
static_assert(extract<Pair>(reflect_object(pair)).a == 3);
static_assert(object_of(^^g) == reflect_object(g));
static_assert(object_of(^^ref) == reflect_object(g));
static_assert(object_of(reflect_object(g)) == reflect_object(g));

// reflect_function: the function.
static_assert(reflect_function(fn) == ^^fn);
static_assert(extract<void (*)()>(^^fn) == &fn);
static_assert(extract<int (*)(int)>(^^twice<int>)(4) == 8);
static_assert(extract<int (*)()>(^^S::sget)() == 5);

// Variables, enumerators, members.
static_assert(extract<int>(^^g) == 42);
static_assert(extract<const int &>(^^g) == 42);
static_assert(extract<int>(^^ref) == 42);
static_assert(extract<E>(^^e1) == e1);
static_assert(extract<int S::*>(^^S::m) == &S::m);
static_assert(extract<int (S::*)() const>(^^S::get) == &S::get);
// A pointer to member with a path (a member of a base).
struct PB { int x; };
struct PD : PB { int y; };
constexpr int PD::*pm = &PB::x;
constexpr PD pd{{7}, 2};
static_assert(extract<int PD::*>(^^pm) == pm);
static_assert(pd.*extract<int PD::*>(^^pm) == 7);

// constant_of.
static_assert(constant_of(^^g) == reflect_constant(42));
static_assert(constant_of(^^ref) == reflect_constant(42));
static_assert(constant_of(reflect_object(g)) == reflect_constant(42));
static_assert(constant_of(reflect_constant(7)) == reflect_constant(7));
static_assert(constant_of(^^e2) == reflect_constant(e2));
static_assert(constant_of(^^pair) == reflect_constant(Pair{3, 4}));
static_assert(constant_of(^^fn) == ^^fn);

// Errors: the initializer of a constexpr variable is manifestly constant-evaluated,
// so the consteval calls in it are not immediate invocations of their own: one
// error (the variable's) with the notes of the failed evaluation.
constexpr info c1 = reflect_constant(NotStructural{}); // expected-error {{must be initialized by a constant expression}} \
  // expected-note@*:* {{values of non-structural type 'NotStructural' cannot be represented as reflections}} \
  // expected-note {{in call to}}
constexpr int x1 = extract<long>(reflect_constant(1)); // expected-error {{must be initialized by a constant expression}} \
  // expected-note@*:* {{reflected value of type 'int' cannot be extracted as a value of type 'long'}} \
  // expected-note {{in call to}}
constexpr int x2 = extract<int>(^^int); // expected-error {{must be initialized by a constant expression}} \
  // expected-note@*:* {{cannot extract a value from a reflection of a type}} \
  // expected-note {{in call to}}
constexpr int x3 = extract<int>(^^mut); // expected-error {{must be initialized by a constant expression}} \
  // expected-note@*:* {{read of non-const variable 'mut'}} \
  // expected-note@*:* {{declared here}}
constexpr int x4 = extract<int &>(^^mut); // expected-error {{must be initialized by a constant expression}} \
  // expected-note@*:* {{cannot extract a reference from a reflection of a variable}} \
  // expected-note {{in call to}}
constexpr int S::*x5 = extract<int S::*>(^^S::bits); // expected-error {{must be initialized by a constant expression}} \
  // expected-note@*:* {{cannot extract a pointer to member from a reflection of a bit-field}} \
  // expected-note {{in call to}}
constexpr void (*x6)() noexcept = extract<void (*)() noexcept>(^^fn); // expected-error {{must be initialized by a constant expression}} \
  // expected-note@*:* {{a pointer of type 'void (*)() noexcept' cannot be extracted from a reflection of a function whose pointer has type 'void (*)()'}} \
  // expected-note {{in call to}}
consteval info local() {
  int l = 0;
  return reflect_object(l); // expected-note@*:* {{provided object cannot be represented by a reflection}} \
                            // expected-note {{in call to}}
}
constexpr info c2 = local(); // expected-error {{must be initialized by a constant expression}} \
                             // expected-note {{in call to}}
const int arr_nc[] = {1, 2};
constexpr info c3 = constant_of(^^arr_nc); // expected-error {{must be initialized by a constant expression}} \
  // expected-note@*:* {{read of non-constexpr variable 'arr_nc'}} \
  // expected-note {{in call to}}
constexpr int arr2d[2][2] = {};
constexpr info c4 = constant_of(^^arr2d); // expected-error {{must be initialized by a constant expression}} \
  // expected-note@*:* {{values of non-structural type 'int[2]' cannot be represented as reflections}} \
  // expected-note {{in call to}}
