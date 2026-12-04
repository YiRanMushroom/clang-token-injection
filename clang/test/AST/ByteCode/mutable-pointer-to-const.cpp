// RUN: %clang_cc1 -std=c++11 -fexperimental-new-constant-interpreter -verify=expected,both %s
// RUN: %clang_cc1 -std=c++20 -fexperimental-new-constant-interpreter -verify=expected,both %s
// RUN: %clang_cc1 -std=c++11 -verify=ref,both %s
// RUN: %clang_cc1 -std=c++20 -verify=ref,both %s

// A variable of pointer type is read like any other object: only if it is
// constexpr, or const with a constant initializer. A const pointee does not
// make the pointer itself constant.

const int *p = nullptr; // both-note 2{{declared here}}
constexpr bool b1 = !p; // both-error {{must be initialized by a constant expression}} \
                        // both-note {{read of non-constexpr variable 'p'}}
constexpr bool b2 = p == nullptr; // both-error {{must be initialized by a constant expression}} \
                                  // both-note {{read of non-constexpr variable 'p'}}

int x = 0;
const int *q = &x; // both-note {{declared here}}
constexpr const int *pq = q; // both-error {{must be initialized by a constant expression}} \
                             // both-note {{read of non-constexpr variable 'q'}}

// What must stay constant still is.
constexpr const int *cp = nullptr;
static_assert(!cp, "");
constexpr const int *cq = &x;
static_assert(cq == &x, "");

// A reference is usable in constant expressions when its initializer is a
// constant expression, whatever the constness of its referent.
int &rx = x;
const int &crx = x;
static_assert(&rx == &x, "");
static_assert(&crx == &x, "");
constexpr int *prx = &rx;
static_assert(prx == &x, "");
