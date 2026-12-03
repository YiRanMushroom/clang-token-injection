// Converted from gcc/testsuite/g++.dg/token-injection/inject-exit-iterator-interface.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §2.4 — M3 exit: iterator_interface on non-template classes, direct path and adaptor path
// The paper's implementation as written.  It needs the §2.4 extension to
// reflection: members_of on a class that is still being defined, observing the
// members declared so far (inject-members-of-incomplete.C tests that alone).
// Friend declarations are not observable, so the user-written operators below
// are members.

#include <meta>
#include <compare>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <string_view>
#include <type_traits>

template <class B> constexpr bool base_can_deref   = requires(B const& b) { *b; };
template <class B> constexpr bool base_can_pre_inc = requires(B& b) { ++b; };
template <class B> constexpr bool base_can_eq      =
    requires(B const& a, B const& b) { { a == b } -> std::convertible_to<bool>; };

struct IterConfig {
    std::meta::info iterator_concept;
    std::meta::info value_type;
    std::meta::info difference_type = ^^std::ptrdiff_t;
    std::meta::info adaptor = std::meta::info();
};

// Which operators has the user declared SO FAR in the class being defined?
// Caveat: We don't see friend declarations, that's still TBD for what the interface should be
consteval auto declares_op(std::meta::info cls, std::meta::operators which) -> bool {
    for (auto m : members_of(cls, std::meta::access_context::unchecked()))
        if (is_operator_function(m) && operator_of(m) == which)
            return true;
    return false;
}

consteval auto declares_fn(std::meta::info cls, std::string_view name) -> bool {
    for (auto m : members_of(cls, std::meta::access_context::unchecked()))
        if (has_identifier(m) && identifier_of(m) == name)
            return true;
    return false;
}

consteval auto iterator_interface(std::meta::info cls, IterConfig cfg) -> void {
    using namespace std::meta;

    auto ts = ^^{
        using iterator_concept = \(cfg.iterator_concept);
        using value_type = \(cfg.value_type);
        using difference_type = \(cfg.difference_type);
    };

    bool plus_eq  = declares_op(cls, op_plus_equals);
    bool minus    = declares_op(cls, op_minus);
    bool pre_inc  = declares_op(cls, op_plus_plus);
    bool pre_dec  = declares_op(cls, op_minus_minus);
    bool eq       = declares_op(cls, op_equals_equals);
    bool deref    = declares_op(cls, op_star);

    if (cfg.adaptor != std::meta::info()) {
        // Adaptor path: defer to cfg.adaptor for all operations
        info base_t = type_of(cfg.adaptor);
        bool base_deref   = extract<bool>(substitute(^^base_can_deref, {base_t}));
        bool base_pre_inc = extract<bool>(substitute(^^base_can_pre_inc, {base_t}));
        bool base_eq      = extract<bool>(substitute(^^base_can_eq, {base_t}));

        if (base_deref && !deref) {
            ts += ^^{ constexpr decltype(auto) operator*() const { return *this->\(cfg.adaptor); } };
        }
        if (base_pre_inc && !pre_inc) {
            ts += ^^{ constexpr auto operator++() -> \(cls)& { ++this->\(cfg.adaptor); return *this; } };
        }
        if (base_pre_inc) {
            ts += ^^{ constexpr auto operator++(int) -> \(cls) { auto tmp = *this; ++*this; return tmp; } };
        }
        if (base_eq && !eq) {
            ts += ^^{
                friend constexpr bool operator==(\(cls) const& a, \(cls) const& b) {
                    return a.\(cfg.adaptor) == b.\(cfg.adaptor);
                }
            };
        }
        queue_injection(ts);
        return;
    }

    // Direct path: decide based on visible members.
    // Wrong signatures error in the injected bodies at definition time — can't check these yet
    if (plus_eq) {
        ts += ^^{
            constexpr auto operator++() -> \(cls)& { *this += 1; return *this; }
            constexpr auto operator++(int) -> \(cls) { auto tmp = *this; ++*this; return tmp; }
            constexpr auto operator--() -> \(cls)& { *this += -1; return *this; }
            constexpr auto operator--(int) -> \(cls) { auto tmp = *this; --*this; return tmp; }
            constexpr auto operator-=(std::ptrdiff_t n) -> \(cls)& { *this += -n; return *this; }
            constexpr decltype(auto) operator[](std::ptrdiff_t n) const { auto tmp = *this; tmp += n; return *tmp; }
            friend constexpr auto operator+(\(cls) it, std::ptrdiff_t n) -> \(cls) { it += n; return it; }
            friend constexpr auto operator+(std::ptrdiff_t n, \(cls) it) -> \(cls) { it += n; return it; }
            friend constexpr auto operator-(\(cls) it, std::ptrdiff_t n) -> \(cls) { it += -n; return it; }
        };
    } else {
        if (pre_inc) {
            ts += ^^{ constexpr auto operator++(int) -> \(cls) { auto tmp = *this; ++*this; return tmp; } };
        }
        if (pre_dec) {
            ts += ^^{ constexpr auto operator--(int) -> \(cls) { auto tmp = *this; --*this; return tmp; } };
        }
    }
    if (minus) {
        if (!eq) {
            ts += ^^{
                friend constexpr bool operator==(\(cls) const& a, \(cls) const& b) { return (a - b) == 0; }
            };
        }
        ts += ^^{
            friend constexpr auto operator<=>(\(cls) const& a, \(cls) const& b) { return (a - b) <=> 0; }
        };
    }
    queue_injection(ts);
}

// ---- direct path, random access: the user writes *, += and - only ----
struct Counting {
    int v;
    constexpr int operator*() const { return v; }
    constexpr Counting& operator+=(std::ptrdiff_t n) { v += static_cast<int>(n); return *this; }
    constexpr std::ptrdiff_t operator-(Counting const& o) const { return v - o.v; }

    consteval {
        iterator_interface(^^Counting, {
            .iterator_concept = ^^std::random_access_iterator_tag,
            .value_type = ^^int,
        });
    }
};

static_assert(std::same_as<Counting::iterator_concept, std::random_access_iterator_tag>);
static_assert(std::same_as<Counting::value_type, int>);
static_assert(std::same_as<Counting::difference_type, std::ptrdiff_t>);
static_assert(std::same_as<decltype(++std::declval<Counting&>()), Counting&>);
static_assert(std::same_as<decltype(std::declval<Counting&>()++), Counting>);
static_assert(Counting{3}[4] == 7);
static_assert(*(Counting{3} + 2) == 5 && *(2 + Counting{3}) == 5 && *(Counting{3} - 2) == 1);
static_assert(Counting{3} == Counting{3} && Counting{3} != Counting{4});
static_assert(Counting{3} < Counting{4});

// ---- direct path, bidirectional: the user writes ++ and -- (no +=, no -) ----
struct Stepper {
    int v;
    constexpr int operator*() const { return v; }
    constexpr Stepper& operator++() { ++v; return *this; }
    constexpr Stepper& operator--() { --v; return *this; }
    constexpr bool operator==(Stepper const&) const = default;

    consteval {
        iterator_interface(^^Stepper, {
            .iterator_concept = ^^std::bidirectional_iterator_tag,
            .value_type = ^^int,
        });
    }
};
template <class T> concept has_subscript = requires(T t) { t[0]; };
static_assert(!has_subscript<Stepper>);          // only the two postfix forms were injected
static_assert(std::same_as<decltype(std::declval<Stepper&>()--), Stepper>);

// ---- adaptor path: everything forwards to the member `p` ----
struct Wrapped {
    int const* p;

    consteval {
        iterator_interface(^^Wrapped, {
            .iterator_concept = ^^std::forward_iterator_tag,
            .value_type = ^^int,
            .adaptor = ^^p,
        });
    }
};
static_assert(std::same_as<decltype(*std::declval<Wrapped const&>()), int const&>);

int main() {
    Counting c{1};
    Counting old = c++;
    if (*old != 1 || *c != 2) __builtin_abort();
    --c;
    c -= 1;
    if (*c != 0) __builtin_abort();

    Stepper s{5};
    Stepper was = s--;
    if (*was != 5 || *s != 4) __builtin_abort();

    int data[] = {10, 20, 30};
    Wrapped w{data};
    Wrapped first = w++;
    ++w;
    if (*first != 10 || *w != 30) __builtin_abort();
    if (!(first == Wrapped{data}) || first == w) __builtin_abort();
}
