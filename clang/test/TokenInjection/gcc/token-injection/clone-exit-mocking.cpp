// Converted from gcc/testsuite/g++.dg/token-injection/clone-exit-mocking.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §2.8 — M10 exit: mock<I> overrides every virtual function of I from a cloned declaration (make_override, make_noexcept, argument_list_for)
// The paper's example, except that the mock is the non-template class
// MockCalculator: a consteval block that queues an injection inside a class
// template is M6 and `sorry` in this tree.

#include <algorithm>
#include <cassert>
#include <functional>
#include <meta>
#include <gtl/tokens>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

struct Calculator {
    virtual ~Calculator() = default;
    virtual int add(int a, int b) = 0;
    virtual int negate(int x) const = 0;           // const virtual
    virtual std::string describe() const = 0;      // class-type result
    virtual void reset() = 0;                      // void
    virtual int increment(int x, int by = 1) = 0;  // default argument
    virtual int fast(int x) const noexcept = 0;    // noexcept virtual
};

struct MockCalculator : Calculator {
    mutable std::vector<std::string_view> calls_;

    int call_count(std::string_view name) const {
        return std::ranges::count(calls_, name);
    }

    consteval {
        for (std::meta::info m : members_of(^^Calculator, std::meta::access_context::current())) {
            if (not is_function(m)
                or not is_virtual(m)
                or is_destructor(m)
                or is_operator_function(m)
                or is_conversion_function(m)) {
                continue;
            }

            auto name = identifier_of(m);
            auto d = make_override(declaration_of(m));
            if (is_noexcept(type_of(m))) {
                d = make_noexcept(d);
            }
            std::meta::info ret = return_type_of(m);

            // The handler member's type: std::function<R(Params...)>.
            auto ptypes = gtl::list_builder(^^{ , });
            for (std::meta::info p : parameters_of(m)) {
                ptypes += ^^{ \(type_of(p)) };
            }

            // Forward the clone's parameters (p0, p1, ...) into the handler.
            auto args = argument_list_for(d);

            // The handler named {name}_
            auto handler = std::meta::id(name, "_");
            queue_injection(^^{
                public:
                std::function<\(ret)(\(ptypes))> \(handler);
            });

            // The full override
            queue_injection(^^{
                public:
                \(d) {
                    calls_.push_back(\(std::meta::str_lit(name)));
                    if (\(handler)) {
                        return \(handler)(\(args));
                    } else {
                        return \(ret)();
                    }
                }
            });
        }
    }
};


auto run_twice(Calculator& c, int start) -> int {
    c.reset();
    return c.increment(c.increment(start));  // uses the default 'by'
}

// The noexcept was put back by make_noexcept (an override of a noexcept
// virtual must be noexcept, so without it the class would be ill-formed).
static_assert(noexcept(std::declval<MockCalculator const&>().fast(1)));
static_assert(!noexcept(std::declval<MockCalculator&>().add(1, 2)));
static_assert(!std::is_abstract_v<MockCalculator>);

auto main() -> int {
    MockCalculator m;
    m.add_ = [](int a, int b) { return a + b; };
    m.increment_ = [](int x, int by) { return x + by; };
    Calculator& c = m;

    // Virtual dispatch lands in the mock.
    assert(c.add(2, 3) == 5);

    // Uninteresting calls (no handler) return a default-constructed result.
    assert(c.negate(5) == 0);
    assert(c.describe() == "");

    // Handlers can be (re)set mid-test.
    m.negate_ = [](int x) { return -x; };
    assert(c.negate(7) == -7);

    // The cloned default argument works through both static types. (GMock's
    // MOCK_METHOD cannot mock a defaulted parameter at all.)
    assert(c.increment(41) == 42);
    assert(m.increment(10, 5) == 15);

    // Drive it through interface-only code.
    assert(run_twice(c, 0) == 2);

    // The noexcept member mocks like any other.
    m.fast_ = [](int x) { return x * 3; };
    assert(c.fast(5) == 15);

    // Expectations.
    assert(m.call_count("add") == 1);
    assert(m.call_count("negate") == 2);
    assert(m.call_count("describe") == 1);
    assert(m.call_count("reset") == 1);
    assert(m.call_count("increment") == 4);
    assert(m.calls_.front() == "add");
}

// Notes on the paper's code:
// - `return \(ret)();` with ret reflecting void is `return void();`: valid.
// - `m.increment(10, 5)` goes through the mock's own declaration, so the
//   clone carries the default argument `by = 1` too (`c.increment(41)` uses
//   Calculator's).  A direct check:
static_assert(requires (MockCalculator& mk) { mk.increment(1); });
// - the handler is called from const overrides (negate, fast); std::function's
//   operator() is const, so this works without `mutable`.
