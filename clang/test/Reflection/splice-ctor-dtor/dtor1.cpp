// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -fsplice-ctor-dtor -fexperimental-new-constant-interpreter %s -o %t
// RUN: %t
//
// Ported from GCC g++.dg/splice-ctor-dtor/dtor1.C (X5, T7-X5).
// Destructor splices in member calls already work.

// X5: obj.[:dtor:]() and ptr->[:dtor:]() are explicit destructor calls.

#include <meta>
#include <new>
using namespace std::meta;

int log_[8], nlog;

struct B
{
  int id;
  B (int id) : id (id) {}
  ~B () { log_[nlog++] = id; }
};
struct D : B
{
  D (int id) : B (id) {}
  ~D () { log_[nlog++] = 100 + id; }
};

struct VB
{
  virtual ~VB () { log_[nlog++] = 1; }
};
struct VD : VB
{
  ~VD () override { log_[nlog++] = 2; }
};

struct Triv { int i; };
struct Self
{
  ~Self () { log_[nlog++] = 9; }
  void kill () { this->[:^^Self::~Self:](); }
};
struct V { virtual ~V () {} };
struct M : virtual V
{
  int m;
  M (int m) : m (m) {}
  ~M () { log_[nlog++] = m; }
};

consteval info
dtor (info cls)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_destructor (m))
      return m;
  return info ();
}

constexpr info db = ^^B::~B;
constexpr info dd = dtor (^^D);

int
main ()
{
  alignas (D) unsigned char buf[sizeof (D)];

  // obj.[:dtor:]()
  B *b = new (buf) B (5);
  (*b).[:db:]();
  if (nlog != 1 || log_[0] != 5)
    __builtin_abort ();

  // ptr->[:dtor:]()
  nlog = 0;
  b = new (buf) B (6);
  b->[:db:]();
  if (nlog != 1 || log_[0] != 6)
    __builtin_abort ();
  static_assert (std::same_as<decltype (b->[:db:]()), void>);

  // The destructor of the class itself runs the base one too.
  nlog = 0;
  D *d = new (buf) D (7);
  d->[:dd:]();
  if (nlog != 2 || log_[0] != 107 || log_[1] != 7)
    __builtin_abort ();

  // A base class destructor on a derived object destroys the base
  // subobject only.
  nlog = 0;
  d = new (buf) D (8);
  d->[:db:]();
  if (nlog != 1 || log_[0] != 8)
    __builtin_abort ();
  nlog = 0;
  (*d).[:db:]();
  if (nlog != 1 || log_[0] != 8)
    __builtin_abort ();

  // A virtual destructor is called virtually, like vb->~VB () and like
  // vb->[:^^VB::f:]() for a virtual member function.
  alignas (VD) unsigned char vbuf[sizeof (VD)];
  nlog = 0;
  VB *vb = new (vbuf) VD;
  vb->[:^^VB::~VB:]();
  if (nlog != 2 || log_[0] != 2 || log_[1] != 1)
    __builtin_abort ();
  nlog = 0;
  VD *vd = new (vbuf) VD;
  vd->[:dtor (^^VB):]();
  if (nlog != 2 || log_[0] != 2 || log_[1] != 1)
    __builtin_abort ();

  // this->, a const object, a class with virtual bases, a lambda.
  nlog = 0;
  alignas (Self) unsigned char sbuf[sizeof (Self)];
  Self *sp = new (sbuf) Self;
  sp->kill ();
  const Self *csp = new (sbuf) Self;
  csp->[:^^Self::~Self:]();
  if (nlog != 2 || log_[1] != 9)
    __builtin_abort ();
  nlog = 0;
  alignas (M) unsigned char mbuf[sizeof (M)];
  M *mp = new (mbuf) M (4);
  [mp] { mp->[:^^M::~M:](); } ();
  if (nlog != 1 || log_[0] != 4)
    __builtin_abort ();

  // Trivial destructor.
  Triv t = { 3 };
  t.[:dtor (^^Triv):]();
  Triv *tp = &t;
  tp->[:^^Triv::~Triv:]();
}
