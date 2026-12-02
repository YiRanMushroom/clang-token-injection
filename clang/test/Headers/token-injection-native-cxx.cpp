// The C++ layers of the native interface: token_injection_native.hpp (C++17,
// what a native macro library is written with) and token_injection_wire.hpp
// in both modes (native code with TOKEN_INJECTION_RUNTIME, compile time with
// std::meta::info). The check value of a wire type is the same in both modes
// and the same as with the GCC implementation (WIRE_CHECK_* below).
//
// The headers include the C++ standard library, so this test compiles with
// the driver and the host's library.
// REQUIRES: system-linux

// RUN: %clang -fsyntax-only -std=c++17 -Wall -Wextra -pedantic -Werror -DTOKEN_INJECTION_RUNTIME %s
// RUN: %clang -fsyntax-only -std=c++20 -Wall -Wextra -pedantic -Werror -DTOKEN_INJECTION_RUNTIME %s
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Wextra -Werror %s
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Wextra -Werror %s -fexperimental-new-constant-interpreter

#include <token_injection_wire.hpp>

#define WIRE_CHECK_SHAPE 0xc388751577c8fb1cull
#define WIRE_CHECK_OUTER 0xd702bdc25fa25730ull

enum class color : int { red, green };

struct shape {
  std::string name;
  int n;
  std::vector<int> v;
  color c;
  double w;
  bool b;
  TIN_WIRE(shape, name, n, v, c, w, b)
};

struct outer {
  shape s;
  std::vector<shape> all;
  unsigned long long id;
  TIN_WIRE(outer, s, all, id)
};

static_assert(tin::wire::check<std::tuple<int>>("x") != 0, "");
static_assert(shape::wire_check == WIRE_CHECK_SHAPE, "");
static_assert(outer::wire_check == WIRE_CHECK_OUTER, "");

#ifdef TOKEN_INJECTION_RUNTIME

static_assert(tin::is_wire<shape>::value && tin::is_wire<outer>::value, "");
static_assert(!tin::is_wire<int>::value, "");

struct with_info {
  tin::wire::info type;
  unsigned u;
  TIN_WIRE(with_info, type, u)
};

// The C table directly.
extern "C" TIN_EXPORT tin_result c_level(const tin_api *api, tin_seq args,
                                         tin_seq *result) {
  tin_seq out = api->seq_new();
  for (uint32_t i = 0, n = api->seq_size(args); i < n; ++i)
    if (tin_info r = api->token_entity(api->seq_at(args, i)))
      api->seq_append_entity(out, api->type_of(r));
  *result = out;
  return {true, nullptr};
}

// Layer (a), version 1 and 2.
extern "C" TIN_EXPORT tin_result accessors(const tin_api *api, tin_seq args,
                                           tin_seq *result) {
  return tin::run(api, args, result, [](tin::token_sequence in) {
    tin::token_sequence out;
    tin::info cls = in[0].entity();
    for (tin::info m : tin::nonstatic_data_members_of(cls)) {
      out += tin::type_of(m);
      out += std::string(" get_") + std::string(tin::identifier_of(m)) +
             "() const { return " + std::string(tin::identifier_of(m)) +
             "; }";
    }
    if (tin::is_public(cls) && tin::bases_of(cls).empty())
      tin::warning_at(in[0], "no bases");
    for (tin::token t : in)
      if (t.kind() == tin::token_kind::identifier && t.spelling())
        out += t;
    tin::depend_on_file("input.txt");
    return out;
  });
}

// Layer (b), the typed layer.
extern "C" TIN_EXPORT tin_result typed(const tin_api *api, tin_seq args,
                                       tin_seq *result) {
  using namespace tin::typed;
  return tin::run(api, args, result, [](tin::token_sequence in) {
    tin::token_sequence out;
    class_type c = make<class_type>(in[0].entity());
    for (data_member m : c.get_data_members()) {
      type t = m.get_type();
      out += t;
      out += m.get_identifier();
      out += ";";
      if (m.is_private())
        throw tin::token_error(in[0], "private member");
    }
    tin::typed::result<namespace_> ns =
        handle(c.get_parent().get_info()).try_into<namespace_>();
    if (!ns)
      out += ns.error();
    return out;
  });
}

// Version 3: call by reflection, wire values, value tokens.
extern "C" TIN_EXPORT tin_result version3(const tin_api *api, tin_seq args,
                                          tin_seq *result) {
  return tin::run<3>(api, args, result, [](tin::token_sequence in) {
    tin::token_sequence out;
    tin::info fn = tin::lookup("geo::make_outer");
    outer o = tin::invoke<outer>(fn, tin::reflect_constant(3));
    shape s = tin::value_of<shape>(in[0]);
    o.all.push_back(s);
    with_info wi = tin::invoke<with_info>(tin::lookup("geo::describe"), o);
    int n = tin::extract<int>(tin::reflect_constant(wi.u + 1u));
    std::string name = tin::extract<std::string>(tin::lookup("geo::name"));
    tin::append_value(out, tin::lookup("geo::outer"), o);
    tin::append_value(out, tin::reflect_type<int>(), n + int(name.size()));
    tin::invoke<void>(fn);
    return out;
  });
}

#else // compile time

static_assert(__is_same(tin::wire::info, std::meta::info), "");

consteval bool round_trip() {
  shape s{"square", 4, {1, 2}, color::green, 1.5, true};
  auto t = s.to_wire();
  shape r = std::apply([](auto... e) { return shape::from_wire(e...); }, t);
  return r.name == "square" && r.v.size() == 2 && r.c == color::green;
}
static_assert(round_trip());

#endif
