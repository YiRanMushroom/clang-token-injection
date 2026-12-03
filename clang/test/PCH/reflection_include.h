using info = decltype(^^int);

struct Record {};
using Alias = Record;
template <info R> struct Reflected {};
constexpr auto record = ^^Record;
constexpr auto alias = ^^Alias;

struct WithType { using type = int; };
template <class T> consteval info written_type() {
  return ^^typename T::type;
}
constexpr auto typename_type = ^^typename WithType::type;

namespace AliasTemplates {
template <class T = int, class U = T> using Defaults = int;
template <int N, int M = N + 1> using Numbers = int;
template <class... Ts> using Pack = int;
constexpr info defaulted = ^^Defaults<>;
constexpr info number = ^^Numbers<1 + 1>;
constexpr info packed = ^^Pack<int, Record>;
template <info R> using Reflection = int;
constexpr info nested = ^^Reflection<defaulted>;
Reflected<nested> nested_argument;
template <class T> consteval info dependent() { return ^^Defaults<T>; }
template <class... Ts> consteval info pack() { return ^^Pack<Ts...>; }
Reflected<defaulted> defaulted_argument;
Reflected<number> number_argument;
Reflected<packed> pack_argument;
Reflected<alias> ordinary_alias_argument;
}

// Instantiate before serialization so the substituted reflection values
// in these function bodies are also written to the PCH.
template <info R> consteval info identity() { return R; }
static_assert(identity<^^int>() == ^^int);
static_assert(identity<info{}>() == info{});
static_assert(identity<alias>() == alias);
static_assert(identity<AliasTemplates::defaulted>() == AliasTemplates::defaulted);

// Every kind that ^^ forms: in constexpr variables (APValue
// serialization), as template arguments, and in function bodies
// (reflect-expressions of the entity and dependent operand forms).
namespace Kinds {
int v;
namespace N { namespace Inner {} }
namespace NA = N;
enum E { e1, e2 };
struct C { int m; static int s; void f(); };
template <class T> struct CT {};
template <class T> void ft(T);
template <class T> int vt = 0;
template <class T> concept Co = true;
template <class T> using AT = T;
int arr[2];
auto [b1, b2] = arr;
void g(int p);

constexpr info global_ns = ^^::;
constexpr info ns = ^^N;
constexpr info inner = ^^N::Inner;
constexpr info ns_alias = ^^NA;
constexpr info var = ^^v;
constexpr info enumerator = ^^e2;
constexpr info field = ^^C::m;
constexpr info static_member = ^^C::s;
constexpr info member_function = ^^C::f;
constexpr info class_template = ^^CT;
constexpr info function_template = ^^ft;
constexpr info variable_template = ^^vt;
constexpr info concept_reflection = ^^Co;
constexpr info alias_template = ^^AT;
constexpr info binding = ^^b1;
constexpr info function = ^^g;
constexpr info specialization = ^^vt<int>;

Reflected<^^::> global_ns_argument;
Reflected<^^NA> ns_alias_argument;
Reflected<^^e2> enumerator_argument;
Reflected<^^C::m> field_argument;
Reflected<^^CT> class_template_argument;
Reflected<^^Co> concept_argument;
Reflected<^^b1> binding_argument;
Reflected<^^g> function_argument;

consteval info body_entity() { return ^^C::m; }
consteval info body_namespace() { return ^^NA; }
consteval info body_parameter(int p) { return ^^p; }
template <class T> consteval info body_dependent() { return ^^T::s; }
template <template <class> class TT> consteval info body_template() {
  return ^^TT;
}
}
