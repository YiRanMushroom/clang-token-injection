// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/consteval-only-fnptr1.C (P4101 consteval-only
// values, GCC 9b278db6e55): the dg- directives are replaced by -verify
// expectations of Clang's diagnostics, which are on the lines of GCC's.

// P4101R1, Consteval-only Values for C++26: a pointer or pointer-to-member
// to an immediate function is a consteval-only value; a constexpr variable
// may hold one, but it must not be used outside an immediate function
// context.

consteval int plus1 (int x) { return x + 1; }
consteval int (*getfp ()) (int) { return plus1; }
struct O { consteval int f () const { return 1; } };
struct H { int (*fp) (int); int n; };

constexpr auto b = plus1; // #b
constexpr int (*b2) (int) = &plus1;
constexpr auto b3 = getfp ();
constexpr auto b4 = getfp;
constexpr auto c = b;
constexpr auto pm = &O::f;
constexpr H h{plus1, 1}; // #h
struct S { static constexpr auto sm = plus1; };

consteval int f () { return b (1) + c (2) + (O{}.*pm) () + h.fp (0); }
static_assert (b (2) == 3);
static_assert (b2 (2) == 3);
static_assert (b3 (2) == 3);
static_assert (b4 () (2) == 3);
static_assert (S::sm (0) == 1);
static_assert (h.fp (1) == 2);
static_assert (f () == 2 + 3 + 1 + 1);
static_assert (b == plus1);

int n = h.n;		// OK, not consteval-only
int m = b (1);		// OK, constant initialization

// A call through such a variable is an immediate invocation; it is fine
// where it is a constant expression.
int g0 () { return b (1) + (O{}.*pm) () + h.fp (2); }
int g00 () { constexpr auto lb = plus1; return lb (3); }
constexpr int g000 () { return b (1); }

template <typename T>
constexpr int tf (T i) { return b (i); }	// promoted to consteval #tf
static_assert (tf (1) == 2);
int g0000 () { return tf (1); }

void
use_local ()
{
  constexpr auto lb = plus1;
  static_assert (lb (1) == 2);
  if consteval { lb (2); }
  constexpr int k = lb (3);
  (void) k;
}

auto r1 = b;		// expected-error {{'r1' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{a pointer to the immediate function 'plus1' is a consteval-only value}}
const auto *r2 = &b;	// expected-error {{'r2' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{a pointer into the immediate object 'b' is a consteval-only value}}
H r3 = h;		// expected-error {{'r3' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{a pointer to the immediate function 'plus1' is a consteval-only value (subobject fp)}}
const auto r4 = plus1;	// expected-error {{'r4' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{a pointer to the immediate function 'plus1' is a consteval-only value}}
void sink (int (*) (int));
void g1 () { sink (b); }	// expected-error {{consteval-only value outside an immediate function context}} expected-note@#b {{'b' is an immediate variable}}
void g2 () { auto p = b; }	// expected-error {{'p' is initialized with a consteval-only value but is not declared constexpr}} expected-note@#b {{'b' is an immediate variable}}
int g3 (int i) { return b (i); }	// expected-error {{call to consteval function 'plus1' is not a constant expression}} expected-note {{function parameter 'i' with unknown value cannot be used in a constant expression}} expected-note {{declared here}}
int g4 (int i) { constexpr auto lb = plus1; return lb (i); } // expected-error {{call to consteval function 'plus1' is not a constant expression}} expected-note {{function parameter 'i' with unknown value cannot be used in a constant expression}} expected-note {{declared here}}
int g5 (int i) { return h.fp (i); }	// expected-error {{call to consteval function 'plus1' is not a constant expression}} expected-note {{function parameter 'i' with unknown value cannot be used in a constant expression}} expected-note {{declared here}}
int g6 (int i) { return tf (i); }	// expected-error {{call to immediate function 'tf<int>' is not a constant expression}} expected-note {{function parameter 'i' with unknown value cannot be used in a constant expression}} expected-note {{declared here}}
// expected-note@#tf {{'tf<int>' is an immediate function because its body contains a call to a consteval function 'plus1' and that call is not a constant expression}}
H g7 () { return h; }			// expected-error {{consteval-only value outside an immediate function context}} expected-note@#h {{'h' is an immediate variable}}
void sinkh (H);
void g8 () { sinkh (h); }		// expected-error {{consteval-only value outside an immediate function context}} expected-note@#h {{'h' is an immediate variable}}
const H &g9 () { return h; }		// expected-error {{consteval-only value outside an immediate function context}} expected-note@#h {{'h' is an immediate variable}}
int g10 () { return h.n; }		// OK, not consteval-only
int (*g11 ()) (int) { return h.fp; }	// expected-error {{consteval-only value outside an immediate function context}} expected-note@#h {{'h' is an immediate variable}}

// The same for an object with a reflection member.
struct R { decltype (^^int) r; int n; };
constexpr R rr{^^int, 1}; // #rr
R g12 () { return rr; }			// expected-error {{consteval-only value outside an immediate function context}} expected-note@#rr {{'rr' is an immediate variable}}
int g13 () { return rr.n; }		// OK
