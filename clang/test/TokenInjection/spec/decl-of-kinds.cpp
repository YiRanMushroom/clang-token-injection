// recon/spec/behavior.md 12.2: decl_of gives the tokens that begin a
// declaration of the same kind, for every row of the table, and they begin a
// replacement that replace accepts: a data member (mutable, a bit-field's
// width), an enumeration (enum-key, name, the underlying type if written), a
// namespace and a namespace alias, a template with its head (a class or
// function template, a concept), a friend function (friend), and what the
// declaration wrote that is not its body ([[nodiscard]]).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s

#include <meta>
#include <string>
#include <type_traits>
using namespace std::meta;

consteval decorator_result r3(info m) { return replace(^^{ \(decl_of(m)) = 3; }); }
consteval decorator_result rf(info f) { return replace(^^{ \(decl_of(f)) { return 2; } }); }
consteval decorator_result re(info e) { return replace(^^{ \(decl_of(e)) { x, y }; }); }
consteval decorator_result rt(info t) { return replace(^^{ \(decl_of(t)) { T w; }; }); }
consteval decorator_result rft(info t) { return replace(^^{ \(decl_of(t)) { return t + 1; } }); }
consteval decorator_result rco(info t) { return replace(^^{ \(decl_of(t)) = true; }); }

struct N { @r3 int a; @r3 mutable int m; @r3 int bf : 3; };
static_assert(N{}.a == 3 && N{}.bf == 3);
consteval int mut() { const N n; n.m = 4; return n.m; }
static_assert(mut() == 4);

@re enum class E : short { a };
static_assert(std::is_same_v<std::underlying_type_t<E>, short> && (int)E::y == 1);
@re enum F { f0 };
int fy = y;

@rt template <class T> struct TT { };
static_assert(std::is_same_v<decltype(TT<long>{}.w), long>);
@rft template <class T> T tf(T t) { return t; }
static_assert(std::is_same_v<decltype(tf(1L)), long>);
int tf1 = tf(1);
@rco template <class T> concept Co = false;
static_assert(Co<int>);

// friend stays a friend, not a member.
struct HF { int v; @rf friend int fr(HF) { return 1; } };
int t1 = fr(HF{});
int t4 = HF{}.fr(HF{}); // expected-error {{no member named 'fr'}}

// A member function whose default argument is parsed at the end of its class.
struct DA { @rf int dm(int x = 3) { return x; } };
int dm1 = DA{}.dm(1);

// The attributes it wrote stay.
@rf [[nodiscard]] int nd() { return 1; }
void use() { nd(); } // expected-warning {{ignoring return value}}

// What it gives, for the rows whose replacement is not shown above.
consteval std::string shown(info r) { return std::string(display_string_of(decl_of(r))); }
namespace NS { }
namespace NA = NS;
inline namespace IN { }
static_assert(shown(^^NS) == "namespace NS");
static_assert(shown(^^NA) == "namespace NA");
static_assert(shown(^^IN) == "inline namespace IN");
enum class G : unsigned char { };
enum class H { };
enum struct K { };
static_assert(shown(^^G) == "enum class G:^^unsigned char");
static_assert(shown(^^H) == "enum class H");
static_assert(shown(^^K) == "enum struct K");
struct Fields { int plain; mutable long m; unsigned bf : 5; };
static_assert(shown(^^Fields::plain) == "^^int plain");
static_assert(shown(^^Fields::m) == "mutable ^^long m");
static_assert(shown(^^Fields::bf) == "^^unsigned int bf: 5");
template <class T, int N = 2> struct Tm { };
static_assert(shown(^^Tm) == "template <class T, int N = 2 >struct Tm");
template <class T> concept C2 = true;
static_assert(shown(^^C2) == "template <class T>concept C2");
template <class T> using Al = T *;
static_assert(shown(^^Al) == "template <class T>using Al");
template <class T> T vt = T();
static_assert(shown(^^vt) == "template <class T>T vt");
template <class T> void ft(T, const T &);
static_assert(shown(^^ft) == "template <class T>^^void ft(T,const T &)");
// A member function's cv- and ref-qualifiers and noexcept; a constructor
// without its member initializers; a template head with its requires-clause.
struct Mf {
  int cr() const && noexcept;
  explicit Mf(long, int = 2);
  template <class U> requires std::is_integral_v<U> U mt(U);
};
static_assert(shown(^^Mf::cr) == "^^int cr()const&&noexcept");
static_assert(shown(^^Mf::mt) == "template <class U> requires std::is_integral_v<U>U mt(U)");
consteval std::string ctor() {
  for (info m : members_of(^^Mf, access_context::unchecked()))
    if (is_constructor(m) && parameters_of(m).size() == 2)
      return shown(m);
  return "";
}
static_assert(ctor() == "explicit Mf(^^long,^^int= 2)");
template <class T> requires (sizeof(T) > 1) struct Rq { };
static_assert(shown(^^Rq) == "template <class T> requires (sizeof(T) > 1)struct Rq");
// An alias template and a variable template, replaced.
consteval decorator_result ra(info a) { return replace(^^{ \(decl_of(a)) = const T *; }); }
@ra template <class T> using Al2 = T *;
static_assert(std::is_same_v<Al2<int>, const int *>);
@r3 template <class T> constexpr int vt2 = 1;
static_assert(vt2<int> == 3);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify %s
