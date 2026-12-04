// The C++ layers of the native interface: gtl/native (C++17,
// what a native macro library is written with) and gtl/wire
// in both modes (native code with TOKEN_INJECTION_RUNTIME, compile time with
// std::meta::info). The check value of a wire type is the same in both modes
// and the same as with the GCC implementation (WIRE_CHECK_* below).
//
// The headers include the C++ standard library, so this test compiles with
// the driver and the host's library.
// REQUIRES: system-linux

// C++17: a one-part qualified name, TIN_WIRE((shape), ...), passes no
// argument for the '...' of a helper macro of <gtl/wire> (allowed from C++20).
// RUN: %clang -fsyntax-only -std=c++17 -Wall -Wextra -pedantic -Werror -Wno-variadic-macro-arguments-omitted -DTOKEN_INJECTION_RUNTIME %s
// RUN: %clang -fsyntax-only -std=c++20 -Wall -Wextra -pedantic -Werror -DTOKEN_INJECTION_RUNTIME %s
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Wextra -Werror %s
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Wextra -Werror %s -fexperimental-new-constant-interpreter

#include <gtl/wire>

#define WIRE_CHECK_SHAPE 0x21a183ae36a45033ull
#define WIRE_CHECK_OUTER 0x8e12207285d230b1ull

enum class color : int { red, green };

struct shape {
  std::string name;
  int n;
  std::vector<int> v;
  color c;
  double w;
  bool b;
  TIN_WIRE((shape), name, n, v, c, w, b)
};

struct outer {
  shape s;
  std::vector<shape> all;
  unsigned long long id;
  TIN_WIRE((outer), s, all, id)
};

static_assert(gtl::native::wire::check<std::tuple<int>>("x") != 0, "");
static_assert(shape::wire_check == WIRE_CHECK_SHAPE, "");
static_assert(outer::wire_check == WIRE_CHECK_OUTER, "");

#ifdef TOKEN_INJECTION_RUNTIME

static_assert(gtl::native::is_wire<shape>::value && gtl::native::is_wire<outer>::value, "");
static_assert(!gtl::native::is_wire<int>::value, "");

struct with_info {
  gtl::native::wire::info type;
  unsigned u;
  TIN_WIRE((with_info), type, u)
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
  return gtl::native::run(api, args, result, [](gtl::native::token_sequence in) {
    gtl::native::token_sequence out;
    gtl::native::info cls = in[0].entity();
    for (gtl::native::info m : gtl::native::nonstatic_data_members_of(cls)) {
      out += gtl::native::type_of(m);
      out += std::string(" get_") + std::string(gtl::native::identifier_of(m)) +
             "() const { return " + std::string(gtl::native::identifier_of(m)) +
             "; }";
    }
    if (gtl::native::is_public(cls) && gtl::native::bases_of(cls).empty())
      gtl::native::warning_at(in[0], "no bases");
    for (gtl::native::token t : in)
      if (t.kind() == gtl::native::token_kind::identifier && t.spelling())
        out += t;
    gtl::native::depend_on_file("input.txt");
    return out;
  });
}

// Layer (b), the typed layer.
extern "C" TIN_EXPORT tin_result typed(const tin_api *api, tin_seq args,
                                       tin_seq *result) {
  using namespace gtl::native::typed;
  return gtl::native::run(api, args, result, [](gtl::native::token_sequence in) {
    gtl::native::token_sequence out;
    class_type c = make<class_type>(in[0].entity());
    for (data_member m : c.get_data_members()) {
      type t = m.get_type();
      out += t;
      out += m.get_identifier();
      out += ";";
      if (m.is_private())
        throw gtl::native::token_error(in[0], "private member");
    }
    gtl::native::typed::result<namespace_> ns =
        handle(c.get_parent().get_info()).try_into<namespace_>();
    if (!ns)
      out += ns.error();
    return out;
  });
}

// Version 3: call by reflection, wire values, value tokens.
extern "C" TIN_EXPORT tin_result version3(const tin_api *api, tin_seq args,
                                          tin_seq *result) {
  return gtl::native::run<3>(api, args, result, [](gtl::native::token_sequence in) {
    gtl::native::token_sequence out;
    gtl::native::info fn = gtl::native::lookup("geo::make_outer");
    outer o = gtl::native::invoke<outer>(fn, gtl::native::reflect_constant(3));
    shape s = gtl::native::value_of<shape>(in[0]);
    o.all.push_back(s);
    with_info wi = gtl::native::invoke<with_info>(gtl::native::lookup("geo::describe"), o);
    int n = gtl::native::extract<int>(gtl::native::reflect_constant(wi.u + 1u));
    std::string name = gtl::native::extract<std::string>(gtl::native::lookup("geo::name"));
    gtl::native::append_value(out, gtl::native::lookup("geo::outer"), o);
    gtl::native::append_value(out, gtl::native::reflect_type<int>(), n + int(name.size()));
    gtl::native::invoke<void>(fn);
    return out;
  });
}

#else // compile time

static_assert(__is_same(gtl::native::wire::info, std::meta::info), "");

consteval bool round_trip() {
  shape s{"square", 4, {1, 2}, color::green, 1.5, true};
  auto t = s.to_wire();
  shape r = std::apply([](auto... e) { return shape::from_wire(e...); }, t);
  return r.name == "square" && r.v.size() == 2 && r.c == color::green;
}
static_assert(round_trip());

#endif
