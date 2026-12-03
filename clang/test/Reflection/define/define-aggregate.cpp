// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// data_member_spec, is_data_member_spec and define_aggregate
// ([meta.reflection.define.aggregate], R5) from the resource <meta>, without
// a standard library; errors caught as std::meta::exception (P3560).

#include <meta>

using std::meta::info;
using std::meta::data_member_spec;
using std::meta::define_aggregate;

struct empty_list {
  constexpr const info *data() const { return nullptr; }
  constexpr __SIZE_TYPE__ size() const { return 0; }
};

// data_member_spec: valid descriptions.
static_assert(std::meta::is_data_member_spec(data_member_spec(^^int, {.name = "a"})));
static_assert(!std::meta::is_data_member_spec(^^int));
static_assert(data_member_spec(^^int, {.name = "a"}) ==
              data_member_spec(^^int, {.name = "a"}));
static_assert(data_member_spec(^^int, {.name = "a"}) !=
              data_member_spec(^^int, {.name = "b"}));
static_assert(data_member_spec(^^int, {.name = "a"}) !=
              data_member_spec(^^int, {.name = "a", .alignment = 8}));

consteval bool valid(info type, std::meta::data_member_options options) {
  try {
    (void)data_member_spec(type, options);
    return true;
  } catch (const std::meta::exception &) {
    return false;
  }
}

struct Incomplete;
using Alias = int;
enum E { e0 };
namespace N {}

static_assert(valid(^^int, {.name = "x"}));
static_assert(valid(^^Alias, {.name = "x"}));
static_assert(valid(^^const int, {.name = "x"}));
static_assert(valid(^^int &, {.name = "x"}));
static_assert(valid(^^Incomplete, {.name = "x"})); // checked by define_aggregate
static_assert(valid(^^int, {.name = u8"x"}));
static_assert(valid(^^int, {.name = u8"été"}));
static_assert(valid(^^int, {.name = "_"}));
static_assert(valid(^^int, {.name = "x", .alignment = 16}));
static_assert(valid(^^int, {.name = "x", .no_unique_address = true}));
static_assert(valid(^^int, {.name = "x", .bit_width = 3}));
static_assert(valid(^^E, {.name = "x", .bit_width = 1}));
static_assert(valid(^^int, {.bit_width = 3}));
static_assert(valid(^^int, {.bit_width = 0}));

// Not a type, not an object or reference type.
static_assert(!valid(info{}, {.name = "x"}));
static_assert(!valid(^^N, {.name = "x"}));
static_assert(!valid(^^e0, {.name = "x"}));
static_assert(!valid(^^void, {.name = "x"}));
static_assert(!valid(^^int(int), {.name = "x"}));
// Names.
static_assert(!valid(^^int, {.name = ""}));
static_assert(!valid(^^int, {.name = "1x"}));
static_assert(!valid(^^int, {.name = "a b"}));
static_assert(!valid(^^int, {.name = "int"}));
static_assert(!valid(^^int, {.name = "and"}));
static_assert(!valid(^^int, {.name = u8"⏰"}));
// Bit-fields.
static_assert(!valid(^^int, {}));
static_assert(!valid(^^float, {.name = "x", .bit_width = 3}));
static_assert(!valid(^^int, {.name = "x", .alignment = 4, .bit_width = 3}));
static_assert(!valid(^^int, {.name = "x", .bit_width = 3, .no_unique_address = true}));
static_assert(!valid(^^int, {.name = "x", .bit_width = -1}));
static_assert(!valid(^^int, {.name = "x", .bit_width = 0}));
static_assert(!valid(^^const int, {.bit_width = 3}));
static_assert(!valid(^^volatile short, {.bit_width = 0}));
// Alignments.
static_assert(!valid(^^int, {.name = "x", .alignment = 0}));
static_assert(!valid(^^int, {.name = "x", .alignment = 3}));
static_assert(!valid(^^int, {.name = "x", .alignment = -4}));
static_assert(!valid(^^int, {.name = "x", .alignment = 1}));

// define_aggregate.
struct S1;
consteval {
  info members[] = {data_member_spec(^^int, {.name = "a"}),
                    data_member_spec(^^char, {.name = "b"})};
  define_aggregate(^^S1, members);
}
static_assert(sizeof(S1) == 2 * sizeof(int));
static_assert(__is_aggregate(S1));
constexpr S1 s1{1, 'x'};
static_assert(s1.a == 1 && s1.b == 'x');
static_assert(std::meta::type_of(^^S1::b) == ^^char);
// identifier_of needs string_view: the builtin behind it.
static_assert(__builtin_meta_identifier_of(^^S1::a)[0] == 'a');

struct S2;
consteval {
  info members[] = {data_member_spec(^^int, {.name = "x", .bit_width = 3}),
                    data_member_spec(^^int, {.bit_width = 0}),
                    data_member_spec(^^int, {.name = "y", .bit_width = 5}),
                    data_member_spec(^^char, {.name = "c", .alignment = 16})};
  define_aggregate(^^S2, members);
}
static_assert(std::meta::bit_size_of(^^S2::x) == 3);
static_assert(std::meta::bit_size_of(^^S2::y) == 5);
static_assert(alignof(S2) == 16);
static_assert(std::meta::offset_of(^^S2::c).bytes == 16);

// An empty class; a union; a class template specialization; members named _.
struct Empty;
consteval { define_aggregate(^^Empty, empty_list{}); }
static_assert(__is_empty(Empty));

union U;
consteval {
  info members[] = {data_member_spec(^^int, {.name = "i"}),
                    data_member_spec(^^double, {.name = "d"})};
  define_aggregate(^^U, members);
}
static_assert(sizeof(U) == sizeof(double));

template <class T> struct Tmpl;
consteval {
  info members[] = {data_member_spec(^^int, {.name = "_"}),
                    data_member_spec(^^int, {.name = "_"})};
  define_aggregate(^^Tmpl<int>, members);
}
static_assert(sizeof(Tmpl<int>) == 2 * sizeof(int));

// A local class, from a consteval block in the same function.
consteval int local() {
  struct L;
  consteval {
    info members[] = {data_member_spec(^^int, {.name = "v"})};
    define_aggregate(^^L, members);
  }
  return L{7}.v;
}
static_assert(local() == 7);

// Errors thrown as std::meta::exception.
consteval bool define_fails(info cls, info member) {
  try {
    info members[] = {member};
    (void)define_aggregate(cls, members);
    return false;
  } catch (const std::meta::exception &) {
    return true;
  }
}
using S1Alias = S1;
struct Inc;
using IncAlias = Inc;
static_assert(define_fails(^^S1, data_member_spec(^^int, {.name = "a"})));  // complete
static_assert(define_fails(^^IncAlias, data_member_spec(^^int, {.name = "a"})));
static_assert(define_fails(^^const Inc, data_member_spec(^^int, {.name = "a"})));
static_assert(define_fails(^^int, data_member_spec(^^int, {.name = "a"})));
static_assert(define_fails(^^Inc, ^^int));
static_assert(define_fails(^^Inc, data_member_spec(^^Incomplete, {.name = "a"})));
consteval bool duplicate_fails() {
  try {
    info members[] = {data_member_spec(^^int, {.name = "a"}),
                      data_member_spec(^^long, {.name = "a"})};
    (void)define_aggregate(^^Inc, members);
    return false;
  } catch (const std::meta::exception &) {
    return true;
  }
}
static_assert(duplicate_fails());

// Only from a consteval block.
static_assert((define_aggregate(^^Inc, empty_list{}), true)); // expected-error {{static assertion expression is not an integral constant expression}} \
  // expected-note@__meta/define.h:* {{cannot produce an injected declaration from a non-plainly constant-evaluated context}} \
  // expected-note 1+ {{in call to}}

// No class scope encloses exactly one of the block and the class.
struct Outer { struct Inner; };
consteval { define_aggregate(^^Outer::Inner, empty_list{}); } // expected-error {{could not evaluate consteval block}} \
  // expected-note@__meta/define.h:* {{cannot define 'Outer::Inner' from this consteval block: the class 'Outer' encloses one of them but not the other}} \
  // expected-note 1+ {{in call to}}
