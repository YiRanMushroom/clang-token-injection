// Converted from gcc/testsuite/g++.dg/token-injection/clone-bindings-head.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §2.9 — push-based structured bindings for any template shape: on_template_defined clones the template head with declaration_of
// The paper's example without the M9 annotation hooks (on_template_defined,
// inject_members), which this tree does not have: the hook is an ordinary
// consteval function called from a consteval block after each template, and
// the injected member is written with a preprocessor macro.

#include <cstddef>
#include <cstdint>
#include <meta>
#include <tuple>
#include <type_traits>

consteval auto inject_bindings(std::meta::info tmpl) -> void {
    // declaration_of on a class template: a clone of its template head.
    auto d = declaration_of(tmpl);
    auto head = template_parameter_list_for(d, {.defaults = false});
    auto args = template_argument_list_for(d);
    auto self = ^^{ \(tmpl)<\(args)> };

    queue_injection(^^std, ^^{
        template <\(head)>
        struct tuple_size<\(self)>
            : integral_constant<size_t, size(\(self)::tuple_elements)>
        { };

        template <size_t I, \(head)>
        struct tuple_element<I, \(self)> {
            using type = [: type_of(\(self)::tuple_elements[I]) :];
        };
    });
}

// What inject_members would add to each class.
#define GET_MEMBER     template <std::size_t I, class Self>     constexpr auto get(this Self&& self) -> decltype(auto) {         return (((Self&&)self).[: tuple_elements[I] :]);     }

// The paper's subject: unary, so head is `class T0` and args is `T0`.
template <class T>
class wide_result {
    T hi;
    T lo;

public:
    constexpr wide_result(T hi, T lo) : hi(hi), lo(lo) { }

    static constexpr std::meta::info tuple_elements[] = {^^hi, ^^lo};
    GET_MEMBER
};
consteval { inject_bindings(^^wide_result); }

static_assert(std::tuple_size_v<wide_result<std::uint64_t>> == 2);
static_assert(std::is_same_v<std::tuple_element_t<1, wide_result<short>>, short>);

// "This now will work for all template shapes": a non-type parameter and a
// default argument, which the `class... Ts` catch-all of §2.5 cannot match.
template <class T, std::size_t Tag, class U = T>
struct tagged_pair {
    T first;
    U second;

    static constexpr std::meta::info tuple_elements[] = {^^first, ^^second};
    GET_MEMBER
};
consteval { inject_bindings(^^tagged_pair); }

static_assert(std::tuple_size_v<tagged_pair<int, 7>> == 2);
static_assert(std::is_same_v<std::tuple_element_t<1, tagged_pair<int, 7, char>>, char>);

// A parameter pack at the end.
template <class Head, class... Tail>
struct head_only {
    Head head;
    static constexpr std::meta::info tuple_elements[] = {^^head};
    GET_MEMBER
};
consteval { inject_bindings(^^head_only); }
static_assert(std::tuple_size_v<head_only<int, char, long>> == 1);

int main() {
    auto [hi, lo] = wide_result<std::uint64_t>(123, 456);
    if (hi != 123 || lo != 456) __builtin_abort();

    auto [a, b] = tagged_pair<int, 7, char>{1, 'x'};
    if (a != 1 || b != 'x') __builtin_abort();

    auto [h] = head_only<int, char>{9};
    if (h != 9) __builtin_abort();
}

// TODO(api): inside the tokens injected into std, `size(...)` on an array of
// info and `type_of` rely on unqualified/ADL lookup from namespace std
// (std::size, std::meta::type_of), as in the paper.
