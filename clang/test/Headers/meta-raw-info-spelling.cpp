// A std::meta::info stored in raw memory loads back as the same value
// (recon/spec/behavior.md 17.6): a type keeps the spelling it was reflected
// with, also when an equal type was stored before with another spelling.
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Xclang -ftoken-injection -Xclang -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

#include <gtl/vector>
#include <meta>
#include <string_view>

namespace raw = std::meta::raw;
using std::meta::info;

using host_size = unsigned long long; // as size_t
using dev_size = unsigned long long;  // as VkDeviceSize
using flag = unsigned;                // as VkBool32

void f(host_size *a, dev_size *b, unsigned long long *c, flag d, unsigned e);
struct S {
  dev_size *p;
  host_size *q;
  flag r;
};

// The loaded value is the stored one: equal, and spelled the same.
consteval bool same(info loaded, info stored) {
  return loaded == stored && std::meta::display_string_of(loaded) ==
                                 std::meta::display_string_of(stored);
}

consteval bool store_and_load() {
  constexpr info types[] = {^^host_size *, ^^dev_size *,
                            ^^unsigned long long *, ^^flag, ^^unsigned};
  constexpr std::size_t n = std::size(types);
  raw::address p = raw::alloc(n * sizeof(info));
  for (std::size_t i = 0; i != n; ++i)
    raw::store<info>(p + i * sizeof(info), types[i]);
  bool ok = true;
  for (std::size_t i = 0; i != n; ++i)
    ok = ok && same(raw::load<info>(p + i * sizeof(info)), types[i]);
  raw::free(p);
  return ok && std::meta::identifier_of(types[3]) == "flag";
}
static_assert(store_and_load());

consteval bool parameter_types() {
  gtl::vector<info> v;
  for (info p : gtl::parameters_of(^^f))
    v.push_back(std::meta::type_of(p));
  std::vector<info> ps = std::meta::parameters_of(^^f);
  bool ok = v.size() == ps.size();
  for (std::size_t i = 0; ok && i != ps.size(); ++i)
    ok = same(v[i], std::meta::type_of(ps[i]));
  return ok && v[0] == v[1] && v[1] == v[2];
}
static_assert(parameter_types());

consteval bool member_types() {
  auto ctx = std::meta::access_context::current();
  gtl::vector<info> v;
  for (info m : gtl::nonstatic_data_members_of(^^S, ctx))
    v.push_back(std::meta::type_of(m));
  std::vector<info> ms = std::meta::nonstatic_data_members_of(^^S, ctx);
  bool ok = v.size() == ms.size();
  for (std::size_t i = 0; ok && i != ms.size(); ++i)
    ok = same(v[i], std::meta::type_of(ms[i]));
  return ok && same(v[0], ^^dev_size *) && same(v[1], ^^host_size *);
}
static_assert(member_types());
