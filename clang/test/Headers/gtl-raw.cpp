// <gtl/raw> (recon/spec/behavior.md 17.6): unchecked memory for constant
// evaluation. Addresses are real 64-bit addresses; nothing is checked.
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Xclang -ftoken-injection -Xclang -verify %s -fexperimental-new-constant-interpreter

#include <gtl/raw>
#include <string_view>

namespace raw = gtl::raw;
enum class E : short { a = -3 };
static_assert(std::is_same_v<raw::address, std::uint64_t>);

consteval bool primitives() {
  raw::address p = raw::alloc(64);
  raw::store<int>(p, -7);
  raw::store<unsigned long long>(p + 8, 0x0123456789abcdefULL);
  raw::store<double>(p + 16, 0.5);
  raw::store<E>(p + 24, E::a);
  raw::store<bool>(p + 26, true);
  raw::store<std::meta::info>(p + 32, ^^E);
  raw::store<std::meta::info>(p + 40, std::meta::info());
  bool ok = raw::load<int>(p) == -7 &&
            raw::load<unsigned long long>(p + 8) == 0x0123456789abcdefULL &&
            raw::load<double>(p + 16) == 0.5 && raw::load<E>(p + 24) == E::a &&
            raw::load<bool>(p + 26) && raw::load<std::meta::info>(p + 32) == (^^E) &&
            raw::load<std::meta::info>(p + 40) == std::meta::info();
  // Equal reflections are the same bytes.
  raw::store<std::meta::info>(p + 48, ^^E);
  ok = ok && raw::compare(p + 32, p + 48, sizeof(std::meta::info)) == 0;

  raw::address q = raw::alloc(16);
  raw::set(q, 'x', 16);
  raw::copy_from(q, "hello");
  raw::copy(q + 5, q, 5); // "hellohello" + "xxxxxx"
  ok = ok && raw::compare(q, "hellohellox") == 0 && raw::compare(q, "hellp") < 0 &&
       raw::find(q, 16, 'o') == 4 && raw::find(q, 10, 'x') == 10 &&
       raw::search(q, 10, q + 1, 3, 2) == 6 &&
       raw::search(q, 10, q + 9, 2) == std::size_t(-1) &&
       raw::compare(q, q + 5, 5) == 0 && raw::compare(q, q + 10, 1) < 0;
  std::string_view v = raw::view(q, 10);
  raw::free(q);
  raw::free(p);
  return ok && v == "hellohello" && v.data()[10] == '\0';
}
static_assert(primitives());

// Classes and arrays of raw-storable types, in the program's layout.
struct P { char c; double d; };
struct Q : P { std::meta::info r; E e[2]; raw::address a; };
struct Ref { int &r; };
struct Ptr { int *p; };
struct Bits { int b : 3; };
union U { int i; };
struct NotTrivial { NotTrivial(const NotTrivial &); };
static_assert(raw::storable<P> && raw::storable<Q> && raw::storable<int[3]>);
static_assert(!raw::storable<Ref> && !raw::storable<Ptr> && !raw::storable<Bits> &&
              !raw::storable<U> && !raw::storable<NotTrivial> && !raw::storable<int *>);
consteval bool objects() {
  raw::address p = raw::alloc(2 * sizeof(Q));
  Q q;
  q.c = 'x'; q.d = 2.5; q.r = ^^Q; q.e[0] = E::a; q.e[1] = E{7}; q.a = 42;
  raw::store<Q>(p + sizeof(Q), q);
  // Members are at their offsets.
  bool ok = raw::load<char>(p + sizeof(Q) + offsetof(P, c)) == 'x' &&
            raw::load<double>(p + sizeof(Q) + offsetof(P, d)) == 2.5 &&
            raw::load<std::meta::info>(p + sizeof(Q) + std::meta::offset_of(^^Q::r).bytes) == (^^Q);
  Q l = raw::load<Q>(p + sizeof(Q));
  ok = ok && l.c == 'x' && l.d == 2.5 && l.r == (^^Q) && l.e[1] == E{7} && l.a == 42;
  int arr[3] = {1, 2, 3};
  raw::store<int[3]>(p, arr);
  ok = ok && raw::load<int>(p + 2 * sizeof(int)) == 3;
  raw::free(p);
  return ok;
}
static_assert(objects());

struct C { int a, b; static int s; };
consteval std::size_t members() {
  raw::address p = raw::alloc(2 * sizeof(std::meta::info));
  auto ctx = std::meta::access_context::unchecked();
  std::size_t n = raw::gather(p, 1, ^^C, raw::list::nonstatic_data_members, ctx);
  if (n == 2)
    n = raw::gather(p, 2, ^^C, raw::list::nonstatic_data_members, ctx);
  bool ok = raw::load<std::meta::info>(p + sizeof(std::meta::info)) == (^^C::b);
  raw::free(p);
  return ok ? n : 0;
}
static_assert(members() == 2);

// Memory still allocated when an evaluation succeeds is an error, noted at the
// call outside the library that allocated it.
consteval raw::address leak() {
  return raw::alloc(8); // expected-note {{allocation performed here was not deallocated}}
}
constexpr raw::address kept = leak(); // expected-error {{constexpr variable 'kept' must be initialized by a constant expression}}
consteval int twice() {
  for (int i = 0; i != 2; ++i)
    raw::alloc(1); // expected-note {{allocation performed here was not deallocated (along with 1 other memory leak)}}
  raw::alloc(1); // expected-note {{allocation performed here was not deallocated}}
  return 0;
}
static_assert(twice() == 0); // expected-error {{static assertion expression is not an integral constant expression}}

// Freeing an address alloc did not give in this evaluation is an error.
consteval bool free_other() {
  raw::free(64); // expected-note {{in call to 'free(64)'}}
  // expected-note@* {{subexpression not valid in a constant expression}}
  return true;
}
static_assert(free_other()); // expected-error {{static assertion expression is not an integral constant expression}} expected-note {{in call to}}
