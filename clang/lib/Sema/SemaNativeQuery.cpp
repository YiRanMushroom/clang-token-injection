//===--- SemaNativeQuery.cpp - Native code asking the compiler ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  std::meta::native: during a native call, native code asks the compiler
//  (lib/Headers/cxx/__meta/native_query.h).
//
//  A query names a std::meta function; the compiler answers it directly,
//  with the metafunction builtin that implements the function (the
//  evaluators' own core, meta::evaluateDirect), and encodes the result here.
//  Nothing is evaluated. The rows of native_queries.def give the kind of
//  each result; a row whose function is one builtin of the same name needs
//  no binding of its own.
//
//  Reflections cross as handles of the native call that obtained them
//  (QueryFrame): the generation of the call in the high 32 bits, an index in
//  its table in the low ones; 0 is the null reflection. A handle of a call
//  that has ended (other than the one that ended last, whose result is being
//  read) is stale.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/MetaDirect.h"
#include "clang/AST/TokenSequence.h"
#include "clang/AST/TokenSequenceLexing.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Lex/PPCallbacks.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/MandatedEvaluation.h"
#include "clang/Sema/NativeHost.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaNative.h"
#include "clang/Sema/SemaProxy.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Sema/TokenInjectionHandler.h"
#include "llvm/ADT/FoldingSet.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/CrashRecoveryContext.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/SaveAndRestore.h"
#include "llvm/Support/Signals.h"
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>

using namespace clang;

namespace {
/// A decoded std::meta::wire_data value (wire.h __serialize).
struct Wire {
  char Kind = 0; // 'i', 'u', 'I', 'f', 's', 'l' (a packed list 'a' is read
                 // as 'l')
  long long I = 0;
  unsigned long long U = 0;
  std::string S;
  std::vector<Wire> L;
  // 'f': the class byte (0 finite, 1 infinity, 2 NaN; 0x80 the sign), and
  // for a finite value v = (Hi * 2^64 + Lo) * 2^E (wire.h). 'I', an integer
  // 'i' and 'u' cannot hold, of any width: FClass 0x80 if it is negative,
  // the magnitude Mag (a multiple of 64 bits).
  unsigned char FClass = 0;
  long long E = 0;
  unsigned long long Hi = 0, Lo = 0;
  llvm::APInt Mag;

  unsigned long long asU() const {
    return Kind == 'i' ? (unsigned long long)I : U;
  }
  long long asI() const { return Kind == 'u' ? (long long)U : I; }
};

bool get8(const char *&P, const char *E, unsigned long long &V) {
  if (E - P < 8)
    return false;
  V = 0;
  for (int I = 0; I < 8; ++I)
    V |= (unsigned long long)(unsigned char)P[I] << (8 * I);
  P += 8;
  return true;
}

/// 'I': the sign, the count of words, the words, least significant first.
bool parseBigInteger(const char *&P, const char *E, Wire &W) {
  unsigned long long N = 0;
  if (P == E || (unsigned char)*P > 1)
    return false;
  W.FClass = *P++ ? 0x80 : 0;
  if (!get8(P, E, N) || N > (unsigned long long)(E - P) / 8)
    return false;
  SmallVector<uint64_t, 4> Words(std::max(N, 1ull), 0);
  for (unsigned long long I = 0, X; I != N; ++I) {
    get8(P, E, X);
    Words[I] = X;
  }
  W.Mag = llvm::APInt(64 * Words.size(), Words);
  return true;
}

/// 'a': a list of integers stored as they are: the element class ('i', 'u',
/// 'b'), its size, the count, the values. Read as a list 'l'.
bool parsePackedList(const char *&P, const char *E, Wire &W) {
  unsigned long long N = 0;
  if (E - P < 2)
    return false;
  char Class = P[0];
  unsigned Size = (unsigned char)P[1];
  P += 2;
  if ((Class != 'i' && Class != 'u' && Class != 'b') ||
      (Size != 1 && Size != 2 && Size != 4 && Size != 8) ||
      (Class == 'b' && Size != 1) || !get8(P, E, N) ||
      N > (unsigned long long)(E - P) / Size)
    return false;
  W.Kind = 'l';
  W.L.resize(N);
  for (Wire &X : W.L) {
    unsigned long long V = 0;
    std::memcpy(&V, P, Size);
    P += Size;
    if (Class == 'i') {
      unsigned Shift = 64 - 8 * Size;
      X.Kind = 'i';
      X.I = (long long)(V << Shift) >> Shift;
    } else {
      X.Kind = 'u';
      X.U = Class == 'b' ? V != 0 : V;
    }
  }
  return true;
}

/// 'f': the class byte, then for a finite value the exponent and the two
/// words of the odd part.
bool parseFloat(const char *&P, const char *E, Wire &W) {
  if (P == E)
    return false;
  W.FClass = (unsigned char)*P++;
  if ((W.FClass & 0x7f) > 2)
    return false;
  if ((W.FClass & 0x7f) != 0)
    return true;
  unsigned long long X;
  if (!get8(P, E, X) || !get8(P, E, W.Hi) || !get8(P, E, W.Lo))
    return false;
  W.E = (long long)X;
  return true;
}

bool parseWire(const char *&P, const char *E, Wire &W, unsigned Depth = 0) {
  if (P == E || Depth > 64)
    return false;
  W.Kind = *P++;
  unsigned long long N = 0;
  switch (W.Kind) {
  case 'i':
    if (!get8(P, E, N))
      return false;
    W.I = (long long)N;
    return true;
  case 'u':
    return get8(P, E, W.U);
  case 'I':
    return parseBigInteger(P, E, W);
  case 's':
    if (!get8(P, E, N) || (unsigned long long)(E - P) < N)
      return false;
    W.S.assign(P, N);
    P += N;
    return true;
  case 'l':
    if (!get8(P, E, N) || N > (unsigned long long)(E - P))
      return false;
    W.L.resize(N);
    for (Wire &X : W.L)
      if (!parseWire(P, E, X, Depth + 1))
        return false;
    return true;
  case 'a':
    return parsePackedList(P, E, W);
  case 'f':
    return parseFloat(P, E, W);
  default:
    return false;
  }
}

void put8(std::string &S, unsigned long long V) {
  for (int I = 0; I < 8; ++I)
    S += char((V >> (8 * I)) & 0xff);
}

/// The error of a query whose arguments its function does not take.
constexpr const char *NoMatchingCall = "no matching function";

/// The error of a reflection a native call obtained, used after it ended.
constexpr const char *StaleInfo = "a std::meta::native::info used after the "
                                  "native call that obtained it ended";

/// The answer { 1, message }: the query failed with \p Message.
std::string failedAnswer(const Twine &Message) {
  std::string Text = Message.str();
  std::string S = "l";
  put8(S, 2);
  S += 'i';
  put8(S, 1);
  S += 's';
  put8(S, Text.size());
  S += Text;
  return S;
}

/// The answer { 0, result }: \p Result is the result, already encoded.
std::string successfulAnswer(StringRef Result) {
  std::string S = "l";
  put8(S, 2);
  S += 'i';
  put8(S, 0);
  S += Result.str();
  return S;
}

/// The SemaNative answering queries in this thread (in-process calls).
thread_local SemaNative *ActiveNative = nullptr;

int hostQuery(const char *In, unsigned long long N, char **Out,
              unsigned long long *OutN) {
  // The compiler's code: a crash here is the compiler's, not the native
  // code's (NativeCallGuard.cpp).
  llvm::CrashRecoveryContext::ForeignCodeScope Compiler(/*Foreign=*/false);
  std::string Answer;
  int Status = 1;
  if (ActiveNative)
    Status = ActiveNative->answerQuery(StringRef(In, N), Answer);
  else
    Answer = "no native call is running in this thread";
  char *Buf = static_cast<char *>(std::malloc(Answer.size() + 1));
  if (!Buf)
    return 1;
  std::memcpy(Buf, Answer.data(), Answer.size());
  *Out = Buf;
  *OutN = Answer.size();
  return Status;
}

void hostFree(char *P) { std::free(P); }
} // namespace

/// Native code that calls exit in a call would end the compilation with its
/// status, 0 included, and no output: an error at the call instead. Written
/// here, not through the diagnostics engine, whose consumer may hold the
/// diagnostics of the evaluation the call is in until it ends.
void SemaNative::onExit() {
  SemaNative *N = ActiveNative;
  if (!N || !N->Running)
    return;
  PresumedLoc P = N->S.getSourceManager().getPresumedLoc(N->Running->Loc);
  llvm::raw_ostream &OS = llvm::errs();
  if (P.isValid())
    OS << P.getFilename() << ':' << P.getLine() << ':' << P.getColumn() << ": ";
  OS << "error: call of native function '" << N->Running->Name
     << "' exited the compiler\n";
  OS.flush();
  // The outputs begun (a temporary object file) go, as after a signal.
  llvm::sys::RunInterruptHandlers();
  std::_Exit(1);
}

void SemaNative::installInProcessHost() {
  static std::once_flag Once;
  std::call_once(Once, [] {
    std::atexit(SemaNative::onExit);
    // In the table the executable exports (NativeHost.h); a compiler
    // embedded in another program has none: native code finds no host.
    if (native_host::Table *T = native_host::find()) {
      T->Free = hostFree;
      T->Query = hostQuery;
    }
  });
}

SemaNative *SemaNative::exchangeActive(SemaNative *N) {
  return std::exchange(ActiveNative, N);
}

//===----------------------------------------------------------------------===//
// Handles
//===----------------------------------------------------------------------===//

// A handle: bits 63-42 the generation of its call, 41-21 the number of its
// identity + 1, 20-0 the number of its value + 1. native::info compares and
// hashes bits 63-21 (__meta/native.h).
static constexpr unsigned ValueBits = 21, IdentityBits = 21;

uint64_t SemaNative::QueryFrame::handleOf(size_t Value) const {
  return uint64_t(Generation) << (IdentityBits + ValueBits) |
         uint64_t(IdentityOf[Value] + 1) << ValueBits | uint64_t(Value + 1);
}

size_t SemaNative::QueryFrame::push(const APValue &R, uint32_t Identity) {
  Handles.push_back(R);
  IdentityOf.push_back(Identity);
  return Handles.size() - 1;
}

uint64_t SemaNative::QueryFrame::add(const APValue &R) {
  if (R.isReflection() && R.getReflection().isNull())
    return 0;
  // Equal token sequences are not the same tokens: their tokens have origins
  // of their own (an argument's token, a fresh one), so each is a value and
  // an identity of its own.
  if (R.isReflection() && R.getReflection().isTokenSequence())
    return handleOf(push(R, Identities++));
  std::optional<std::pair<unsigned, const void *>> Key;
  if (R.isReflection()) {
    ReflectionValue V = R.getReflection();
    Key.emplace(unsigned(V.getKind()), V.getOpaqueOperand());
    auto It = ByValue.find(*Key);
    if (It != ByValue.end())
      return handleOf(It->second);
  }
  llvm::FoldingSetNodeID ID;
  R.Profile(ID);
  auto &Same = ByHash[ID.computeHash()];
  size_t I;
  auto Equal =
      llvm::find_if(Same, [&](const auto &E) { return E.first == ID; });
  if (Equal == Same.end()) {
    I = push(R, Identities++);
    Same.emplace_back(std::move(ID), I);
  } else if (!Key) {
    return handleOf(Equal->second); // an equal value is the same value
  } else {
    // An equal reflection spelled otherwise: a value of its own.
    I = push(R, IdentityOf[Equal->second]);
  }
  if (Key)
    ByValue[*Key] = I;
  return handleOf(I);
}

uint64_t SemaNative::handleFor(const APValue &R, bool ForNextCall) {
  if (ForNextCall) {
    if (!Pending) {
      Pending.emplace();
      Pending->Generation = NextGeneration++;
    }
    return Pending->add(R);
  }
  if (Frames.empty())
    return 0;
  return Frames.back().add(R);
}

const APValue *SemaNative::reflectionOf(uint64_t H) const {
  uint32_t Gen = uint32_t(H >> (IdentityBits + ValueBits));
  size_t Index = size_t(H & ((uint64_t(1) << ValueBits) - 1));
  auto From = [&](const QueryFrame &F) -> const APValue * {
    if (F.Generation != Gen || Index == 0 || Index > F.Handles.size())
      return nullptr;
    return &F.Handles[Index - 1];
  };
  for (const QueryFrame &F : Frames)
    if (const APValue *V = From(F))
      return V;
  // The call that ended last, while its result is read: after it ended,
  // or inside the call that made it (a call started later has a later
  // generation). A call running now does not see an earlier call's handles.
  if (Ended && (Frames.empty() || Ended->Generation > Frames.back().Generation))
    if (const APValue *V = From(*Ended))
      return V;
  return nullptr;
}

bool SemaNative::reflectionFor(uint64_t H, APValue &R) {
  if (H == ~uint64_t(0)) {
    R = LastWhere;
    return !R.isAbsent();
  }
  if (H == 0) {
    R = APValue(ReflectionValue());
    return true;
  }
  const APValue *V = reflectionOf(H);
  if (!V)
    return false;
  R = *V;
  return true;
}

void SemaNative::beginCallFrame() {
  QueryFrame F;
  if (Pending) {
    F = std::move(*Pending);
    Pending.reset();
  } else {
    F.Generation = NextGeneration++;
  }
  Frames.push_back(std::move(F));
}

void SemaNative::endCallFrame() {
  Ended = std::move(Frames.back());
  Frames.pop_back();
}

//===----------------------------------------------------------------------===//
// Answering
//===----------------------------------------------------------------------===//

/// The class std::meta::<Name>, or null.
static CXXRecordDecl *metaClass(Sema &S, NamespaceDecl *Meta, StringRef Name,
                                SourceLocation Loc) {
  LookupResult R(S, &S.Context.Idents.get(Name), Loc, Sema::LookupTagName);
  R.setAllowHidden(true);
  S.LookupQualifiedName(R, Meta);
  auto *RD = R.getAsSingle<CXXRecordDecl>();
  R.suppressDiagnostics();
  return RD ? RD->getDefinition() : nullptr;
}

CXXRecordDecl *SemaNative::tokenSequenceClass() {
  if (!TokenSequenceClass)
    if (NamespaceDecl *Meta = S.TokenInjection().literalMetaNamespace())
      TokenSequenceClass =
          metaClass(S, Meta, "token_sequence", SourceLocation());
  return TokenSequenceClass;
}

bool SemaNative::isTokenSequence(QualType T) {
  const CXXRecordDecl *RD = T->getAsCXXRecordDecl();
  CXXRecordDecl *TS = RD ? tokenSequenceClass() : nullptr;
  return TS && declaresSameEntity(RD, TS);
}

//===----------------------------------------------------------------------===//
// Answering directly, with the compiler code that implements the function
//===----------------------------------------------------------------------===//
//
// A query is decoded into values, the metafunction builtin that implements
// the std::meta function is called on them (meta::evaluateDirect, the
// evaluators' own core), and the result is encoded here. Nothing is
// evaluated: no call is built, no expression is checked or constant-
// evaluated. The bindings come from the table native_queries.def (its rows
// give the kind of each result); a row whose std::meta function is one
// builtin of the same name needs nothing more, the others are below.

namespace {

/// A decoded argument of a query (native_query.h: "h", "a", "s", "i", "u",
/// "l", "q", "k").
struct QArg {
  char K = 0;
  APValue R, R2;
  std::string S;
  long long I = 0;
  unsigned long long U = 0;
  /// 'i', 'u': the value at its width (up to 128 bits; I and U are its low
  /// 64).
  llvm::APSInt Int;
  std::vector<APValue> List;
};

/// The kinds of results (native_queries.def), and the ones beyond it.
enum class RK {
  info,
  bool_,
  size,
  text,
  infos,
  access,
  offset,
  location,
  operator_,
  ordering,
  void_,
  tokens,
  token,
  enum_,
  pairs_info_tokens,
  pairs_text,
  token_seqs
};

/// The wire encoding of an answer (wire.h __serialize).
class Enc {
public:
  std::string S;
  void list(size_t N) {
    S += 'l';
    put8(S, N);
  }
  void str(StringRef T) {
    S += 's';
    put8(S, T.size());
    S += T.str();
  }
  void i(long long V) {
    S += 'i';
    put8(S, (unsigned long long)V);
  }
  void u(unsigned long long V) {
    S += 'u';
    put8(S, V);
  }
};

} // namespace

/// The state of answering one query.
class SemaNative::DirectQuery {
public:
  Sema &S;
  SemaNative &N;
  ASTContext &C;
  SourceLocation Loc;
  sema::EvalProxy Proxy;
  std::string Error;
  Enc Out;

  DirectQuery(Sema &S, SemaNative &N, SourceLocation Loc, InjectionSource Src)
      : S(S), N(N), C(S.Context), Loc(Loc), Proxy(S, Src) {}

  /// A placeholder of type \p T for an argument (never evaluated).
  const Expr *placeholder(QualType T) {
    Expr *&E = N.Placeholders[T.getAsOpaquePtr()];
    if (!E)
      E = new (C) OpaqueValueExpr(SourceLocation(), T, VK_PRValue);
    return E;
  }
  meta::DirectArg info(const APValue &R) {
    return {placeholder(C.MetaInfoTy), R, nullptr};
  }
  /// An integer of 64 bits or less as long long or unsigned long long, a
  /// wider one as __int128 or unsigned __int128.
  meta::DirectArg integer(const llvm::APSInt &V) {
    // long long, or the least wider type that holds it: (unsigned) __int128,
    // then a _BitInt.
    unsigned Bits = V.isUnsigned() ? std::max(V.getActiveBits(), 1u)
                                   : V.getSignificantBits();
    QualType T = Bits > 128 ? C.getBitIntType(V.isUnsigned(), Bits)
                 : Bits > 64
                     ? (V.isUnsigned() ? C.UnsignedInt128Ty : C.Int128Ty)
                 : V.isUnsigned() ? C.UnsignedLongLongTy
                                  : C.LongLongTy;
    llvm::APSInt I = V.extOrTrunc(C.getIntWidth(T));
    return {placeholder(T), APValue(I), nullptr};
  }
  meta::DirectArg integer(QualType T, uint64_t V) {
    T = T.isNull() ? C.LongLongTy : T;
    llvm::APSInt I(C.getIntWidth(T), !T->isSignedIntegerOrEnumerationType());
    I = V;
    return {placeholder(T), APValue(I), nullptr};
  }
  meta::DirectArg array(QualType Elt, std::vector<APValue> &A) {
    // A pointer that is not null; the elements are read through \p A.
    return {placeholder(C.getPointerType(Elt.withConst())),
            APValue(APValue::LValueBase(), CharUnits::Zero(),
                    APValue::NoLValuePath(), /*IsNullPtr=*/false),
            &A};
  }
  meta::DirectArg nullPointer(QualType Elt) {
    return {placeholder(C.getPointerType(Elt)),
            APValue(APValue::LValueBase(), CharUnits::Zero(),
                    APValue::NoLValuePath(), /*IsNullPtr=*/true),
            nullptr};
  }
  /// The characters of \p T as values of \p CharTy.
  static std::vector<APValue> chars(StringRef T, QualType CharTy,
                                    ASTContext &C) {
    std::vector<APValue> V;
    V.reserve(T.size());
    unsigned W = C.getIntWidth(CharTy);
    for (char Ch : T)
      V.push_back(APValue(llvm::APSInt(llvm::APInt(W, (unsigned char)Ch),
                                       /*isUnsigned=*/true)));
    return V;
  }

  /// Calls the builtin \p ID; its result type is its prototype's.
  bool call(unsigned ID, ArrayRef<meta::DirectArg> Args, APValue &Result) {
    ASTContext::GetBuiltinTypeError E;
    QualType FT = C.GetBuiltinType(ID, E);
    QualType RT =
        FT.isNull() ? C.VoidTy : FT->castAs<FunctionType>()->getReturnType();
    return meta::evaluateDirect(C, Proxy, ID, RT, Loc, Args, Result, Error);
  }
  bool callInt(unsigned ID, ArrayRef<meta::DirectArg> Args, int64_t &V) {
    APValue R;
    if (!call(ID, Args, R))
      return false;
    V = R.getInt().getExtValue();
    return true;
  }
  bool callText(unsigned ID, ArrayRef<meta::DirectArg> Args,
                std::optional<std::string> &T) {
    APValue R;
    if (!call(ID, Args, R))
      return false;
    T = meta::staticStringOf(R);
    return true;
  }

  uint64_t handle(const APValue &R) { return N.handleFor(R, false); }

  // The encoded values (native_query.h __result_*).
  void encInfo(const APValue &R, char K = 'h') {
    Out.list(2);
    Out.str(StringRef(&K, 1));
    Out.u(handle(R));
  }
  void encU(unsigned long long V) {
    Out.list(2);
    Out.str("u");
    Out.u(V);
  }
  void encI(long long V) {
    Out.list(2);
    Out.str("i");
    Out.i(V);
  }
  void encText(StringRef T) {
    Out.list(2);
    Out.str("s");
    Out.str(T);
  }
  void encInfos(ArrayRef<APValue> L) {
    Out.list(2);
    Out.str("l");
    Out.list(L.size());
    for (const APValue &R : L)
      Out.u(handle(R));
  }
  void encVoid() {
    Out.list(1);
    Out.str("v");
  }
  void encAccess(const APValue &Scope, const APValue &Desig) {
    Out.list(3);
    Out.str("a");
    Out.u(handle(Scope));
    Out.u(handle(Desig));
  }

  /// Encodes \p R, the result of a builtin, as a result of kind \p K.
  bool encode(RK K, const APValue &R) {
    switch (K) {
    case RK::info:
      encInfo(R);
      return true;
    case RK::tokens:
      encInfo(R, 'q');
      return true;
    case RK::token:
      encInfo(R, 'k');
      return true;
    case RK::bool_:
    case RK::size:
      encU(R.getInt().getZExtValue());
      return true;
    case RK::operator_:
    case RK::enum_:
      encI(R.getInt().getExtValue());
      return true;
    case RK::ordering: {
      int64_t V = R.getInt().getExtValue();
      encI(V < 0 ? -1 : V > 0 ? 1 : 0);
      return true;
    }
    case RK::text: {
      std::optional<std::string> T = meta::staticStringOf(R);
      if (!T)
        return false;
      encText(*T);
      return true;
    }
    case RK::void_:
      encVoid();
      return true;
    default:
      return false;
    }
  }
};

namespace {

using Binding =
    std::function<bool(SemaNative::DirectQuery &Q, ArrayRef<QArg> A, RK K)>;

using Query = SemaNative::DirectQuery;

/// Fails the query: its arguments are not ones its function takes.
bool noMatch(Query &Q) {
  Q.Error = NoMatchingCall;
  return false;
}

/// Whether the query's arguments are one argument of the kind \p K.
bool oneArg(ArrayRef<QArg> A, char K) { return A.size() == 1 && A[0].K == K; }

/// The builtin named \p Name ("__builtin_meta_type_of"), or 0.
unsigned builtinID(ASTContext &C, StringRef Name) {
  return C.Idents.get(Name).getBuiltinID();
}

/// One value of the arguments of a query: a reflection, an integer, or an
/// array (of \p Arrays, at Index).
struct FlatValue {
  enum { Info, Int, Arr, Text } K;
  APValue R;
  uint64_t I = 0;
  size_t Index = 0;
};
/// The values of the query's arguments, in order: an access_context is two
/// reflections, a range an array and a count, text an array and a length.
bool flatValues(ASTContext &C, ArrayRef<QArg> A,
                SmallVectorImpl<FlatValue> &Vals,
                std::vector<std::vector<APValue>> &Arrays) {
  Arrays.reserve(A.size());
  for (const QArg &X : A) {
    switch (X.K) {
    case 'h':
    case 'q':
    case 'k':
      Vals.push_back({FlatValue::Info, X.R});
      break;
    case 'a':
      Vals.push_back({FlatValue::Info, X.R});
      Vals.push_back({FlatValue::Info, X.R2});
      break;
    case 'i':
    case 'u':
      Vals.push_back({FlatValue::Int, APValue(), X.U});
      break;
    case 'l':
      Arrays.push_back(X.List);
      Vals.push_back({FlatValue::Arr, APValue(), 0, Arrays.size() - 1});
      Vals.push_back({FlatValue::Int, APValue(), X.List.size()});
      break;
    case 's':
      Arrays.push_back(SemaNative::DirectQuery::chars(X.S, C.CharTy, C));
      Vals.push_back({FlatValue::Text, APValue(), 0, Arrays.size() - 1});
      Vals.push_back({FlatValue::Int, APValue(), X.S.size()});
      break;
    default:
      return false;
    }
  }
  return true;
}

/// The arguments of the builtin \p ID from the query's: each parameter takes
/// the next value (an access_context is two reflections, a range a pointer
/// and a count, text a pointer and a length); a missing trailing integer is
/// 0 (a defaulted parameter of the std::meta function).
bool flatten(SemaNative::DirectQuery &Q, unsigned ID, ArrayRef<QArg> A,
             SmallVectorImpl<meta::DirectArg> &Out,
             std::vector<std::vector<APValue>> &Arrays) {
  ASTContext &C = Q.C;
  ASTContext::GetBuiltinTypeError E;
  QualType FT = C.GetBuiltinType(ID, E);
  const auto *FPT = FT.isNull() ? nullptr : FT->getAs<FunctionProtoType>();
  if (!FPT)
    return false;
  SmallVector<FlatValue, 8> Vals;
  if (!flatValues(C, A, Vals, Arrays))
    return false;
  size_t Next = 0;
  for (QualType P : FPT->getParamTypes()) {
    P = P.getCanonicalType();
    if (P->isPointerType()) {
      QualType Elt = P->getPointeeType().getUnqualifiedType();
      if (Next < Vals.size() &&
          (Vals[Next].K == FlatValue::Arr || Vals[Next].K == FlatValue::Text)) {
        Out.push_back(Q.array(Elt, Arrays[Vals[Next].Index]));
        ++Next;
        continue;
      }
      Out.push_back(Q.nullPointer(Elt));
      continue;
    }
    if (C.hasSameType(P, C.MetaInfoTy)) {
      if (Next >= Vals.size() || Vals[Next].K != FlatValue::Info)
        return false;
      Out.push_back(Q.info(Vals[Next++].R));
      continue;
    }
    if (P->isIntegralOrEnumerationType()) {
      if (Next < Vals.size() && Vals[Next].K == FlatValue::Int) {
        Out.push_back(Q.integer(P, Vals[Next++].I));
        continue;
      }
      if (Next == Vals.size()) {
        Out.push_back(Q.integer(P, 0));
        continue;
      }
      return false;
    }
    return false;
  }
  return Next == Vals.size();
}

/// A row whose std::meta function is the builtin of the same name.
Binding same(unsigned ID) {
  return [ID](SemaNative::DirectQuery &Q, ArrayRef<QArg> A, RK K) {
    SmallVector<meta::DirectArg, 6> Args;
    std::vector<std::vector<APValue>> Arrays;
    if (!flatten(Q, ID, A, Args, Arrays)) {
      return noMatch(Q);
    }
    APValue R;
    if (!Q.call(ID, Args, R))
      return false;
    if (!Q.encode(K, R)) {
      Q.Error = "the result cannot be sent to native code";
      return false;
    }
    return true;
  };
}

/// Every reflection among the arguments, ranges flattened (the type traits
/// take their types as one array).
std::vector<APValue> allInfos(ArrayRef<QArg> A) {
  std::vector<APValue> V;
  for (const QArg &X : A) {
    if (X.K == 'h')
      V.push_back(X.R);
    else if (X.K == 'l')
      V.insert(V.end(), X.List.begin(), X.List.end());
  }
  return V;
}

bool trait(SemaNative::DirectQuery &Q, unsigned Kind, std::vector<APValue> Ts,
           bool &Value) {
  int64_t V = 0;
  meta::DirectArg Args[] = {Q.integer(Q.C.UnsignedIntTy, Kind),
                            Q.array(Q.C.MetaInfoTy, Ts),
                            Q.integer(Q.C.getSizeType(), Ts.size())};
  if (!Q.callInt(Builtin::BI__builtin_meta_type_trait, Args, V))
    return false;
  Value = V != 0;
  return true;
}

Binding traitRow(unsigned Kind) {
  return [Kind](SemaNative::DirectQuery &Q, ArrayRef<QArg> A, RK) {
    bool V = false;
    if (!trait(Q, Kind, allInfos(A), V))
      return false;
    Q.encU(V);
    return true;
  };
}

Binding transformRow(unsigned Kind) {
  return [Kind](SemaNative::DirectQuery &Q, ArrayRef<QArg> A, RK) {
    if (A.size() != 1 || A[0].K != 'h') {
      return noMatch(Q);
    }
    meta::DirectArg Args[] = {Q.integer(Q.C.UnsignedIntTy, Kind),
                              Q.info(A[0].R)};
    APValue R;
    if (!Q.call(Builtin::BI__builtin_meta_type_transform, Args, R))
      return false;
    Q.encInfo(R);
    return true;
  };
}

/// The reflections a member query (meta::MemberQuery) gives for \p R in the
/// access context (\p Scope, \p Desig): __builtin_meta_members_gather, once
/// for the count, once for the reflections.
bool gather(SemaNative::DirectQuery &Q, const APValue &R, unsigned Query,
            const APValue &Scope, const APValue &Desig,
            std::vector<APValue> &Out, bool CountOnly = false) {
  ASTContext &C = Q.C;
  int64_t N = 0;
  {
    meta::DirectArg Args[] = {Q.nullPointer(C.MetaInfoTy),
                              Q.integer(C.getSizeType(), 0),
                              Q.info(R),
                              Q.integer(C.UnsignedIntTy, Query),
                              Q.info(Scope),
                              Q.info(Desig)};
    if (!Q.callInt(Builtin::BI__builtin_meta_members_gather, Args, N))
      return false;
  }
  Out.assign(N, APValue());
  if (CountOnly || !N)
    return true;
  meta::DirectArg Args[] = {Q.array(C.MetaInfoTy, Out),
                            Q.integer(C.getSizeType(), N),
                            Q.info(R),
                            Q.integer(C.UnsignedIntTy, Query),
                            Q.info(Scope),
                            Q.info(Desig)};
  int64_t Ignored;
  return Q.callInt(Builtin::BI__builtin_meta_members_gather, Args, Ignored);
}

Binding gatherRow(unsigned Query) {
  return [Query](SemaNative::DirectQuery &Q, ArrayRef<QArg> A, RK) {
    if (A.empty() || A[0].K != 'h') {
      return noMatch(Q);
    }
    APValue Scope{ReflectionValue()}, Desig{ReflectionValue()};
    if (A.size() == 2 && A[1].K == 'a') {
      Scope = A[1].R;
      Desig = A[1].R2;
    } else if (A.size() == 2 && A[1].K == 'h') {
      // annotations_of_with_type(r, type).
      Desig = A[1].R;
    } else if (A.size() != 1) {
      return noMatch(Q);
    }
    std::vector<APValue> L;
    if (!gather(Q, A[0].R, Query, Scope, Desig, L))
      return false;
    Q.encInfos(L);
    return true;
  };
}

/// has_inaccessible_*: the query yields more without the access check.
Binding inaccessibleRow(unsigned Query) {
  return [Query](SemaNative::DirectQuery &Q, ArrayRef<QArg> A, RK) {
    if (A.size() != 2 || A[0].K != 'h' || A[1].K != 'a') {
      return noMatch(Q);
    }
    APValue Null{ReflectionValue()};
    std::vector<APValue> All, Seen;
    if (!gather(Q, A[0].R, Query, Null, Null, All, true) ||
        !gather(Q, A[0].R, Query, A[1].R, A[1].R2, Seen, true))
      return false;
    Q.encU(All.size() != Seen.size());
    return true;
  };
}

/// A __builtin_ti_* row: the builtin with \p Sel first, then the query's
/// arguments (flattened as for the builtins of std::meta).
Binding selected(unsigned ID, std::vector<int64_t> Sel, RK Kind,
                 std::function<bool(int64_t)> Check = nullptr,
                 StringRef CheckMessage = "") {
  return [=, Msg = CheckMessage.str()](SemaNative::DirectQuery &Q,
                                       ArrayRef<QArg> A, RK) {
    ASTContext &C = Q.C;
    SmallVector<meta::DirectArg, 8> Args;
    std::vector<std::vector<APValue>> Arrays;
    Arrays.reserve(A.size());
    for (int64_t S : Sel)
      Args.push_back(Q.integer(C.IntTy, S));
    for (const QArg &X : A) {
      switch (X.K) {
      case 'h':
      case 'q':
      case 'k':
        Args.push_back(Q.info(X.R));
        break;
      case 'a':
        Args.push_back(Q.info(X.R));
        Args.push_back(Q.info(X.R2));
        break;
      case 'i':
        Args.push_back(Q.integer(C.LongLongTy, X.U));
        break;
      case 'u':
        Args.push_back(Q.integer(C.getSizeType(), X.U));
        break;
      case 's':
        Arrays.push_back(SemaNative::DirectQuery::chars(X.S, C.CharTy, C));
        Args.push_back(Q.array(C.CharTy, Arrays.back()));
        Args.push_back(Q.integer(C.getSizeType(), X.S.size()));
        break;
      default:
        return noMatch(Q);
      }
    }
    APValue R;
    if (!Q.call(ID, Args, R))
      return false;
    if (Check && !Check(R.isInt() ? R.getInt().getExtValue() : 0)) {
      Q.Error = Msg;
      return false;
    }
    if (Kind == RK::bool_ && R.isInt()) {
      Q.encU(R.getInt().getExtValue() != 0);
      return true;
    }
    if (!Q.encode(Kind, R)) {
      // A text result: a null pointer is an error of the query.
      Q.Error = Msg.empty() ? "the result cannot be sent to native code" : Msg;
      return false;
    }
    return true;
  };
}

/// One of the token_sequence operations native code asks for
/// (native_query.h __native_tokens_*): token_seq, token_query, with the
/// checks token_sequence.h makes.
bool tokenSize(SemaNative::DirectQuery &Q, const APValue &S, int64_t &N) {
  meta::DirectArg A[] = {Q.integer(Q.C.IntTy, 0), Q.info(S)};
  return Q.callInt(Builtin::BI__builtin_ti_token_query, A, N);
}

bool tokenSub(SemaNative::DirectQuery &Q, const APValue &S, uint64_t Pos,
              uint64_t N, APValue &R) {
  meta::DirectArg A[] = {Q.integer(Q.C.IntTy, 3), Q.info(S),
                         Q.integer(Q.C.getSizeType(), Pos),
                         Q.integer(Q.C.getSizeType(), N)};
  return Q.call(Builtin::BI__builtin_ti_token_seq, A, R);
}

bool tokenCat(SemaNative::DirectQuery &Q, const APValue &L, const APValue &R,
              APValue &Out) {
  meta::DirectArg A[] = {Q.integer(Q.C.IntTy, 2), Q.info(L), Q.info(R)};
  return Q.call(Builtin::BI__builtin_ti_token_seq, A, Out);
}

bool tokenize(SemaNative::DirectQuery &Q, StringRef Text, APValue &R) {
  std::vector<APValue> Cs =
      SemaNative::DirectQuery::chars(Text, Q.C.CharTy, Q.C);
  meta::DirectArg A[] = {Q.integer(Q.C.IntTy, 10), Q.array(Q.C.CharTy, Cs),
                         Q.integer(Q.C.getSizeType(), Text.size())};
  return Q.call(Builtin::BI__builtin_ti_token_seq, A, R);
}

bool tokenEquals(const APValue &A, const APValue &B) {
  return A.isReflection() && B.isReflection() &&
         A.getReflection() == B.getReflection();
}

/// Members and access (members.h, params.h, annotations.h, access.h).
void addMemberBindings(llvm::StringMap<Binding> &M) {
  M["members_of"] = gatherRow(0);
  M["bases_of"] = gatherRow(1);
  M["static_data_members_of"] = gatherRow(2);
  M["nonstatic_data_members_of"] = gatherRow(3);
  M["subobjects_of"] = gatherRow(4);
  M["enumerators_of"] = gatherRow(5);
  M["template_arguments_of"] = gatherRow(6);
  M["parameters_of"] = gatherRow(7);
  M["annotations_of"] = gatherRow(8);
  M["annotations_of_with_type"] = gatherRow(8);
  M["has_inaccessible_bases"] = inaccessibleRow(1);
  M["has_inaccessible_nonstatic_data_members"] = inaccessibleRow(3);
  M["has_inaccessible_subobjects"] = inaccessibleRow(4);
}

/// access_context::current(): the scope of the call.
bool currentAccess(Query &Q, ArrayRef<QArg> A, RK) {
  if (!A.empty())
    return noMatch(Q);
  APValue Scope;
  if (!Q.call(Builtin::BI__builtin_meta_access_context, {}, Scope))
    return false;
  Q.encAccess(Scope, APValue(ReflectionValue()));
  return true;
}

/// access_context::unprivileged(): the global namespace.
bool unprivilegedAccess(Query &Q, ArrayRef<QArg> A, RK) {
  if (!A.empty())
    return noMatch(Q);
  Q.encAccess(
      APValue(ReflectionValue::makeNamespace(Q.C.getTranslationUnitDecl())),
      APValue(ReflectionValue()));
  return true;
}

/// access_context::via(cls): the same scope, naming the class \p cls.
bool accessVia(Query &Q, ArrayRef<QArg> A, RK) {
  if (A.size() != 2 || A[0].K != 'a' || A[1].K != 'h')
    return noMatch(Q);
  APValue D;
  meta::DirectArg CA[] = {Q.info(A[1].R)};
  if (!Q.call(Builtin::BI__builtin_meta_check_designating_class, CA, D))
    return false;
  Q.encAccess(A[0].R, D);
  return true;
}

/// The scope of the call (scope.h).
void addAccessBindings(llvm::StringMap<Binding> &M) {
  M["access_context::current"] = currentAccess;
  M["access_context::unprivileged"] = unprivilegedAccess;
  M[".via"] = accessVia;
}

/// member_initializers_of(r): pairs of what each initializer initializes
/// and its tokens.
bool memberInitializers(Query &Q, ArrayRef<QArg> A, RK) {
  if (!oneArg(A, 'h'))
    return noMatch(Q);
  int64_t N = 0;
  meta::DirectArg CA[] = {Q.integer(Q.C.IntTy, 3), Q.info(A[0].R)};
  if (!Q.callInt(Builtin::BI__builtin_ti_token_reflection_query, CA, N))
    return false;
  std::vector<std::pair<APValue, APValue>> V;
  for (int64_t I = 0; I != N; ++I) {
    APValue What, Init;
    meta::DirectArg WA[] = {Q.integer(Q.C.IntTy, 4), Q.info(A[0].R),
                            Q.integer(Q.C.LongTy, I)};
    meta::DirectArg IA[] = {Q.integer(Q.C.IntTy, 5), Q.info(A[0].R),
                            Q.integer(Q.C.LongTy, I)};
    if (!Q.call(Builtin::BI__builtin_ti_token_reflection, WA, What) ||
        !Q.call(Builtin::BI__builtin_ti_token_reflection, IA, Init))
      return false;
    V.emplace_back(What, Init);
  }
  Q.Out.list(2);
  Q.Out.str("P");
  Q.Out.list(V.size());
  for (auto &[W, I] : V) {
    Q.Out.list(2);
    Q.Out.u(Q.handle(W));
    Q.Out.u(Q.handle(I));
  }
  return true;
}

/// preprocessor_definitions(r): pairs of each macro's name and replacement.
bool preprocessorDefinitions(Query &Q, ArrayRef<QArg> A, RK) {
  if (!oneArg(A, 'h'))
    return noMatch(Q);
  int64_t N = 0;
  meta::DirectArg CA[] = {Q.integer(Q.C.IntTy, 0), Q.info(A[0].R)};
  if (!Q.callInt(Builtin::BI__builtin_ti_preprocessor_query, CA, N))
    return false;
  std::vector<std::pair<std::string, std::string>> V;
  for (int64_t I = 0; I < N; ++I) {
    std::optional<std::string> Name, Repl;
    meta::DirectArg NA[] = {Q.integer(Q.C.IntTy, 0), Q.info(A[0].R),
                            Q.integer(Q.C.LongTy, I)};
    meta::DirectArg RA[] = {Q.integer(Q.C.IntTy, 1), Q.info(A[0].R),
                            Q.integer(Q.C.LongTy, I)};
    if (!Q.callText(Builtin::BI__builtin_ti_preprocessor_text, NA, Name) ||
        !Q.callText(Builtin::BI__builtin_ti_preprocessor_text, RA, Repl))
      return false;
    V.emplace_back(Name.value_or(""), Repl.value_or(""));
  }
  Q.Out.list(2);
  Q.Out.str("T");
  Q.Out.list(V.size());
  for (auto &[Na, Re] : V) {
    Q.Out.list(2);
    Q.Out.str(Na);
    Q.Out.str(Re);
  }
  return true;
}

/// Modules, token reflections, the preprocessor (modules.h,
/// token-reflections.h, decorators.h, preprocessor.h, annotations.h).
void addModuleAndSourceBindings(llvm::StringMap<Binding> &M) {
  unsigned TM = Builtin::BI__builtin_ti_module;
  unsigned TMQ = Builtin::BI__builtin_ti_module_query;
  unsigned TR = Builtin::BI__builtin_ti_token_reflection;
  unsigned TRQ = Builtin::BI__builtin_ti_token_reflection_query;
  unsigned PP = Builtin::BI__builtin_ti_preprocessor;
  M["current_module"] = selected(TM, {0}, RK::info);
  M["is_exported"] = selected(TMQ, {0}, RK::bool_);
  M["is_native_module"] = selected(TMQ, {1}, RK::bool_);
  M["is_open"] = selected(Builtin::BI__builtin_ti_edit_query, {0}, RK::bool_);
  M["default_argument_of"] = selected(TR, {0}, RK::tokens);
  M["default_initializer_of"] = selected(TR, {1}, RK::tokens);
  M["function_body_of"] = selected(TR, {2}, RK::info);
  M["body_tokens_of"] = selected(TR, {3}, RK::tokens);
  M["class_definition_of"] = selected(TR, {6}, RK::info);
  M["member_specification_tokens_of"] = selected(TR, {7}, RK::tokens);
  M["base_clause_tokens_of"] = selected(TR, {8}, RK::tokens);
  M["declaration_tokens_of"] = selected(TR, {9}, RK::tokens);
  M["initializer_tokens_of"] = selected(TR, {10}, RK::tokens);
  M["is_function_body"] = selected(TRQ, {0}, RK::bool_);
  M["is_class_definition"] = selected(TRQ, {1}, RK::bool_);
  M["class_key_of"] = selected(TRQ, {2}, RK::enum_);
  M["current_preprocessor_context"] = selected(PP, {0}, RK::info);
  M["macro_definitions_of"] = selected(PP, {1}, RK::info);
  M["translation_unit_of"] = selected(PP, {2}, RK::info);
  M["evaluation_place_of"] = selected(PP, {3}, RK::info);
  M["preprocess"] = selected(PP, {4}, RK::tokens);
  M["member_initializers_of"] = memberInitializers;
  M["preprocessor_definitions"] = preprocessorDefinitions;
}

/// entity_of(token): the entity an entity token stands for.
bool entityOf(Query &Q, ArrayRef<QArg> A, RK) {
  if (!oneArg(A, 'k'))
    return noMatch(Q);
  int64_t IsEntity = 0;
  meta::DirectArg EA[] = {Q.integer(Q.C.IntTy, 4), Q.info(A[0].R)};
  if (!Q.callInt(Builtin::BI__builtin_ti_token_query, EA, IsEntity))
    return false;
  if (!IsEntity) {
    Q.Error = "the token is not an entity token";
    return false;
  }
  meta::DirectArg SA[] = {Q.integer(Q.C.IntTy, 11), Q.info(A[0].R)};
  APValue R;
  if (!Q.call(Builtin::BI__builtin_ti_token_seq, SA, R))
    return false;
  Q.encInfo(R);
  return true;
}

/// The reflection of the constant a literal token \p Tok has.
bool literalOf(Query &Q, const APValue &Tok, APValue &R) {
  meta::DirectArg LA[] = {Q.integer(Q.C.IntTy, 13), Q.info(Tok)};
  return Q.call(Builtin::BI__builtin_ti_token_seq, LA, R);
}

/// literal_of(token).
bool literalOfBinding(Query &Q, ArrayRef<QArg> A, RK) {
  if (!oneArg(A, 'k'))
    return noMatch(Q);
  APValue R;
  if (!literalOf(Q, A[0].R, R))
    return false;
  Q.encInfo(R);
  return true;
}

/// Whether \p E is char or char8_t.
bool isNarrowCharType(QualType E) {
  return E->isSpecificBuiltinType(BuiltinType::Char_S) ||
         E->isSpecificBuiltinType(BuiltinType::Char_U) || E->isChar8Type();
}

/// The first \p N characters of the array value \p V: a string literal, or
/// the elements of an array.
bool charactersOf(const APValue &V, unsigned N, std::string &Text) {
  if (V.isLValue()) {
    const auto *SL = dyn_cast_if_present<StringLiteral>(
        V.getLValueBase().dyn_cast<const Expr *>());
    if (!SL)
      return false;
    Text = SL->getBytes().take_front(N).str();
    return true;
  }
  if (!V.isArray())
    return false;
  for (unsigned I = 0; I != N; ++I) {
    const APValue &Ch = I < V.getArrayInitializedElts()
                            ? V.getArrayInitializedElt(I)
                            : V.getArrayFiller();
    Text += static_cast<char>(Ch.getInt().getZExtValue());
  }
  return true;
}

/// gtl::literal_value<std::string>(token): the text of an ordinary or UTF-8
/// string literal, as literal_of reads it.
bool literalText(Query &Q, ArrayRef<QArg> A, RK) {
  if (!oneArg(A, 'k'))
    return noMatch(Q);
  APValue R;
  if (!literalOf(Q, A[0].R, R))
    return false;
  const ReflectionValue &RV = R.getReflection();
  const ReflectedConstant *K = RV.isObject() ? RV.castAsConstant() : nullptr;
  const ConstantArrayType *AT =
      K ? Q.C.getAsConstantArrayType(K->getType()) : nullptr;
  if (!AT || !isNarrowCharType(AT->getElementType().getUnqualifiedType())) {
    Q.Error = "the token is not an ordinary or UTF-8 string literal";
    return false;
  }
  // The object: a template parameter object, whose value is the array of
  // characters, or a string literal.
  const APValue *Obj = &K->getValue();
  if (Obj->isLValue())
    if (const auto *TPO = dyn_cast_if_present<TemplateParamObjectDecl>(
            Obj->getLValueBase().dyn_cast<const ValueDecl *>()))
      Obj = &TPO->getValue();
  std::string Text;
  if (!charactersOf(*Obj, AT->getZExtSize() - 1, Text))
    return noMatch(Q);
  Q.encText(Text);
  return true;
}

/// error_at, warning_at and note_at with the severity \p Sev (0 error, 1
/// warning, 2 note): at a token or token sequence, or, an error or a note,
/// at the declaration a reflection reflects.
Binding diagnosticAt(int Sev) {
  return [Sev](Query &Q, ArrayRef<QArg> A, RK) {
    if (A.size() != 2 || A[1].K != 's')
      return noMatch(Q);
    std::vector<APValue> Cs = Query::chars(A[1].S, Q.C.CharTy, Q.C);
    unsigned ID, Op;
    if (A[0].K == 'h' && Sev != 1) {
      ID = Builtin::BI__builtin_ti_native;
      Op = 13;
    } else if (A[0].K == 'q' || A[0].K == 'k') {
      ID = Builtin::BI__builtin_ti_token_seq;
      Op = 14;
    } else {
      return noMatch(Q);
    }
    meta::DirectArg Args[] = {
        Q.integer(Q.C.IntTy, Op), Q.info(A[0].R), Q.integer(Q.C.IntTy, Sev),
        Q.array(Q.C.CharTy, Cs), Q.integer(Q.C.getSizeType(), Cs.size())};
    APValue R;
    if (!Q.call(ID, Args, R))
      return false;
    Q.encVoid();
    return true;
  };
}

/// The token at \p I of the sequence \p S, checked as token_sequence.h
/// checks it.
bool tokenAt(Query &Q, const APValue &S, int64_t I) {
  int64_t N = 0;
  if (!tokenSize(Q, S, N))
    return false;
  if (I < 0 || I >= N) {
    Q.Error = "token_sequence index out of range";
    return false;
  }
  APValue R;
  if (!tokenSub(Q, S, I, 1, R))
    return false;
  Q.encInfo(R, 'k');
  return true;
}

bool tokensSize(Query &Q, ArrayRef<QArg> A, RK) {
  int64_t N = 0;
  if (!oneArg(A, 'q'))
    return noMatch(Q);
  if (!tokenSize(Q, A[0].R, N))
    return false;
  Q.encU(N);
  return true;
}

bool tokensAt(Query &Q, ArrayRef<QArg> A, RK) {
  if (A.size() != 2 || A[0].K != 'q')
    return noMatch(Q);
  return tokenAt(Q, A[0].R, (int64_t)A[1].U);
}

bool tokensFront(Query &Q, ArrayRef<QArg> A, RK) {
  if (!oneArg(A, 'q'))
    return noMatch(Q);
  return tokenAt(Q, A[0].R, 0);
}

bool tokensBack(Query &Q, ArrayRef<QArg> A, RK) {
  int64_t N = 0;
  if (!oneArg(A, 'q'))
    return noMatch(Q);
  if (!tokenSize(Q, A[0].R, N))
    return false;
  return tokenAt(Q, A[0].R, N - 1);
}

/// token_sequence::subseq(pos, len), checked as token_sequence.h checks it.
bool tokensSubseq(Query &Q, ArrayRef<QArg> A, RK) {
  int64_t N = 0;
  if (A.size() != 3 || A[0].K != 'q')
    return noMatch(Q);
  if (!tokenSize(Q, A[0].R, N))
    return false;
  uint64_t Pos = A[1].U, Len = A[2].U;
  if (Pos > (uint64_t)N) {
    Q.Error = "token_sequence::subseq position out of range";
    return false;
  }
  if (Len != ~0ULL && Len > N - Pos) {
    Q.Error = "token_sequence::subseq range out of range";
    return false;
  }
  APValue R;
  if (!tokenSub(Q, A[0].R, Pos, Len, R))
    return false;
  Q.encInfo(R, 'q');
  return true;
}

/// A token sequence or token followed by another.
bool tokensConcat(Query &Q, ArrayRef<QArg> A, RK) {
  if (A.size() != 2)
    return noMatch(Q);
  APValue R;
  if (!tokenCat(Q, A[0].R, A[1].R, R))
    return false;
  Q.encInfo(R, 'q');
  return true;
}

/// Whether two token sequences or tokens are the same tokens.
bool tokensEqual(Query &Q, ArrayRef<QArg> A, RK) {
  if (A.size() != 2)
    return noMatch(Q);
  Q.encU(tokenEquals(A[0].R, A[1].R));
  return true;
}

/// access_specifier (decorators.h): the tokens public:, protected: or
/// private:.
bool accessSpecifierTokens(Query &Q, ArrayRef<QArg> A, RK) {
  if (A.size() != 1)
    return noMatch(Q);
  static const char *Text[] = {"public:", "protected:", "private:"};
  long long K = A[0].I;
  APValue R;
  if (!tokenize(Q, Text[K == 0 ? 0 : K == 1 ? 1 : 2], R))
    return false;
  Q.encInfo(R, 'q');
  return true;
}

/// The token sequence operation \p Op of the pieces \p Ps, as they are
/// given: text, integers, tokens, and the reflection pieces of
/// __tokenize_at.
bool tokensOfPieces(Query &Q, int Op, ArrayRef<QArg> Ps, APValue &R) {
  ASTContext &C = Q.C;
  SmallVector<meta::DirectArg, 8> Args;
  std::vector<std::vector<APValue>> Arrays;
  Arrays.reserve(Ps.size());
  Args.push_back(Q.integer(C.IntTy, Op));
  for (const QArg &X : Ps) {
    switch (X.K) {
    case 's':
      Arrays.push_back(Query::chars(X.S, C.CharTy, C));
      Args.push_back(Q.array(C.CharTy, Arrays.back()));
      Args.push_back(Q.integer(C.getSizeType(), X.S.size()));
      break;
    case 'i':
    case 'u':
      Args.push_back(Q.integer(X.Int));
      break;
    case 'q':
    case 'k':
    case 'h':
      Args.push_back(Q.info(X.R));
      break;
    default:
      return false;
    }
  }
  return Q.call(Builtin::BI__builtin_ti_token_seq, Args, R);
}

/// tokenize with reflection pieces: the text between them lexed once, each
/// reflection the token \(r) inserts, all concatenated.
bool tokenizeWithReflections(Query &Q, ArrayRef<QArg> A) {
  ASTContext &C = Q.C;
  APValue Acc;
  bool Have = false;
  auto Append = [&](const APValue &X) {
    if (!Have) {
      Acc = X;
      Have = true;
      return true;
    }
    return tokenCat(Q, Acc, X, Acc);
  };
  size_t Begin = 0;
  for (size_t I = 0; I <= A.size(); ++I) {
    if (I != A.size() && A[I].K != 'h')
      continue;
    if (I > Begin) {
      APValue T;
      if (!tokensOfPieces(Q, 10, A.slice(Begin, I - Begin), T) || !Append(T))
        return Q.Error.empty() ? noMatch(Q) : false;
    }
    if (I != A.size()) {
      APValue T;
      meta::DirectArg RA[] = {Q.integer(C.IntTy, 5), Q.info(A[I].R)};
      if (!Q.call(Builtin::BI__builtin_ti_token_seq, RA, T) || !Append(T))
        return false;
    }
    Begin = I + 1;
  }
  if (!Have) {
    meta::DirectArg EA[] = {Q.integer(C.IntTy, 1)};
    if (!Q.call(Builtin::BI__builtin_ti_token_seq, EA, Acc))
      return false;
  }
  Q.encInfo(Acc, 'q');
  return true;
}

/// id (8), str_lit (9), tokenize (10) and __tokenize_at (21: file, line,
/// column, pieces...) of the pieces as they are given (tokens.h).
Binding pieces(int Op) {
  return [Op](Query &Q, ArrayRef<QArg> A, RK) {
    if (Op == 10 && llvm::any_of(A, [](const QArg &X) { return X.K == 'h'; }))
      return tokenizeWithReflections(Q, A);
    APValue R;
    if (!tokensOfPieces(Q, Op, A, R))
      return Q.Error.empty() ? noMatch(Q) : false;
    Q.encInfo(R, Op == 10 || Op == 21 ? 'q' : 'k');
    return true;
  };
}

/// Tokens (tokens.h, token_sequence.h).
void addTokenBindings(llvm::StringMap<Binding> &M) {
  unsigned TQ = Builtin::BI__builtin_ti_token_query;
  unsigned TT = Builtin::BI__builtin_ti_token_text;
  auto NonNegative = [](int64_t V) { return V >= 0; };
  M["is_entity_token"] = selected(TQ, {4}, RK::bool_);
  M["is_value_token"] = selected(TQ, {5}, RK::bool_);
  M["is_joint"] = selected(TQ, {8}, RK::bool_);
  M["token_kind_of"] = selected(TQ, {1}, RK::enum_);
  M["punctuator_of"] =
      selected(TQ, {3}, RK::enum_, NonNegative, "token is not a punctuator");
  M["current_access"] =
      selected(TQ, {6, 0}, RK::enum_, NonNegative,
               "cannot get the current access: the consteval block is not in "
               "a class body");
  M["pretty_string_of"] = selected(TT, {1}, RK::text);
  M["source_text_of"] =
      selected(TT, {4}, RK::text, nullptr,
               "the token sequence is not one piece of source text");
  M["__native_symbol_of_punctuator"] = selected(TT, {3}, RK::text);
  M["entity_of"] = entityOf;
  M["literal_of"] = literalOfBinding;
  M["__literal_text"] = literalText;
  M["error_at"] = diagnosticAt(0);
  M["warning_at"] = diagnosticAt(1);
  M["note_at"] = diagnosticAt(2);
  M["__native_tokens_size"] = tokensSize;
  M["__native_tokens_at"] = tokensAt;
  M["__native_tokens_front"] = tokensFront;
  M["__native_tokens_back"] = tokensBack;
  M["__native_tokens_subseq"] = tokensSubseq;
  M["__native_tokens_plus"] = tokensConcat;
  M["__native_tokens_plus_token"] = tokensConcat;
  M["__native_token_plus_tokens"] = tokensConcat;
  M["__native_tokens_eq"] = tokensEqual;
  M["__native_tokens_eq_token"] = tokensEqual;
  M["__native_token_eq"] = tokensEqual;
  M["__native_access_specifier"] = accessSpecifierTokens;
  M["id"] = pieces(8);
  M["str_lit"] = pieces(9);
  M["tokenize"] = pieces(10);
  M["__tokenize_at"] = pieces(21);
}

/// symbol_of and u8symbol_of an operator: its spelling.
bool operatorSymbol(Query &Q, ArrayRef<QArg> A, RK) {
  if (A.size() != 1 || (A[0].K != 'i' && A[0].K != 'u'))
    return noMatch(Q);
  std::optional<StringRef> S = meta::operatorSymbol(A[0].U);
  if (!S) {
    Q.Error = "not an operator";
    return false;
  }
  Q.encText(*S);
  return true;
}

/// identifier_of(token): the spelling of an identifier token; of a
/// reflection, as the builtin of the same name gives it.
bool identifierOf(Query &Q, ArrayRef<QArg> A, RK K) {
  if (!oneArg(A, 'k'))
    return same(Builtin::BI__builtin_meta_identifier_of)(Q, A, K);
  int64_t Kind = 0;
  meta::DirectArg KA[] = {Q.integer(Q.C.IntTy, 1), Q.info(A[0].R)};
  if (!Q.callInt(Builtin::BI__builtin_ti_token_query, KA, Kind))
    return false;
  if (Kind != 0) {
    Q.Error = "token is not an identifier";
    return false;
  }
  meta::DirectArg TA[] = {Q.integer(Q.C.IntTy, 2), Q.info(A[0].R)};
  std::optional<std::string> Text;
  if (!Q.callText(Builtin::BI__builtin_ti_token_text, TA, Text))
    return false;
  Q.encText(*Text);
  return true;
}

/// offset_of(r): its offset in bytes and bits.
bool offsetOf(Query &Q, ArrayRef<QArg> A, RK) {
  if (!oneArg(A, 'h'))
    return noMatch(Q);
  int64_t Bytes = 0, Bits = 0;
  meta::DirectArg OA[] = {Q.info(A[0].R)};
  if (!Q.callInt(Builtin::BI__builtin_meta_offset_of, OA, Bytes) ||
      !Q.callInt(Builtin::BI__builtin_meta_bit_offset_of, OA, Bits))
    return false;
  Q.Out.list(3);
  Q.Out.str("m");
  Q.Out.i(Bytes);
  Q.Out.i(Bits);
  return true;
}

/// source_location_of(r): file, line, column and function, as
/// __builtin_source_location() gives them at the place of \p r.
bool sourceLocationOf(Query &Q, ArrayRef<QArg> A, RK) {
  if (!oneArg(A, 'h'))
    return noMatch(Q);
  SourceLocation L;
  const DeclContext *DC = nullptr;
  meta::sourceLocationOf(A[0].R.getReflection(), L, DC);
  std::string File, Func;
  unsigned Line = 0, Col = 0;
  if (L.isValid()) {
    const SourceManager &SM = Q.C.getSourceManager();
    PresumedLoc P = SM.getPresumedLoc(SM.getExpansionRange(L).getEnd());
    if (P.isValid()) {
      SmallString<256> Path(P.getFilename());
      Preprocessor::processPathForFileMacro(Path, Q.C.getLangOpts(),
                                            Q.C.getTargetInfo());
      File = Path.str().str();
      Line = P.getLine();
      Col = P.getColumn();
    }
    const auto *D = dyn_cast_if_present<Decl>(DC);
    if (D && !isa<TranslationUnitDecl>(D))
      Func =
          PredefinedExpr::ComputeName(PredefinedIdentKind::PrettyFunction, D);
  }
  Q.Out.list(5);
  Q.Out.str("c");
  Q.Out.str(File);
  Q.Out.u(Line);
  Q.Out.u(Col);
  Q.Out.str(Func);
  return true;
}

/// reflect_constant_string(text) (define.h): the characters and a
/// terminating null as an array constant.
bool reflectConstantString(Query &Q, ArrayRef<QArg> A, RK) {
  if (!oneArg(A, 's'))
    return noMatch(Q);
  ASTContext &C = Q.C;
  std::vector<APValue> Vals;
  for (char Ch : A[0].S + std::string(1, 0)) {
    APValue V;
    meta::DirectArg CA[] = {Q.integer(C.CharTy, (unsigned char)Ch)};
    if (!Q.call(Builtin::BI__builtin_meta_reflect_constant, CA, V))
      return false;
    Vals.push_back(V);
  }
  meta::DirectArg AA[] = {Q.info(APValue(ReflectionValue::makeType(C.CharTy))),
                          Q.array(C.MetaInfoTy, Vals),
                          Q.integer(C.getSizeType(), Vals.size())};
  APValue R;
  if (!Q.call(Builtin::BI__builtin_meta_reflect_constant_array, AA, R))
    return false;
  Q.encInfo(R);
  return true;
}

/// Names and values (names.h, tokens.h, define.h).
void addNameBindings(llvm::StringMap<Binding> &M) {
  unsigned TT = Builtin::BI__builtin_ti_token_text;
  M["__native_symbol_of_operator"] = operatorSymbol;
  M["__native_u8symbol_of_operator"] = operatorSymbol;
  M["u8symbol_of"] = operatorSymbol;
  M["symbol_of"] = selected(TT, {3}, RK::text);
  M["spelling_of"] = selected(TT, {5}, RK::text);
  M["identifier_of"] = identifierOf;
  M["offset_of"] = offsetOf;
  M["source_location_of"] = sourceLocationOf;
  M["reflect_constant_string"] = reflectConstantString;
}

/// lookup(scope, name).
bool lookupBinding(Query &Q, ArrayRef<QArg> A, RK) {
  if (A.size() != 2 || A[0].K != 'h' || A[1].K != 's')
    return noMatch(Q);
  APValue R;
  if (!Q.N.lookup(A[0].R, A[1].S, nullptr, SourceLocation(), R, Q.Error))
    return false;
  Q.encInfo(R);
  return true;
}

/// The services of native code (native_query.h).
void addServiceBindings(llvm::StringMap<Binding> &M) {
  M["lookup"] = lookupBinding;
  M["depends_on"] = selected(Builtin::BI__builtin_ti_native, {11}, RK::text);
  M["error_in_file"] =
      selected(Builtin::BI__builtin_ti_native, {12}, RK::void_);
}

/// The bindings of the std::meta functions that are not one builtin of the
/// same name.
const llvm::StringMap<Binding> &customBindings() {
  static const llvm::StringMap<Binding> M = [] {
    llvm::StringMap<Binding> M;
    addMemberBindings(M);
    addAccessBindings(M);
    addModuleAndSourceBindings(M);
    addTokenBindings(M);
    addNameBindings(M);
    addServiceBindings(M);
    return M;
  }();
  return M;
}

/// The kind of result of each row of native_queries.def.
const llvm::StringMap<RK> &tableKinds() {
  static const llvm::StringMap<RK> M = [] {
    llvm::StringMap<RK> M;
#define __TIN_NATIVE_QUERY(Name, Kind) M[#Name] = RK::Kind##_k;
#define info_k info
#define bool_k bool_
#define size_k size
#define text_k text
#define infos_k infos
#define access_k access
#define offset_k offset
#define location_k location
#define operator_k operator_
#define ordering_k ordering
#define void_k void_
#define tokens_k tokens
#include "../Headers/cxx/__meta/native_queries.def"
#undef __TIN_NATIVE_QUERY
    return M;
  }();
  return M;
}

/// The serialization of \p V, a value of the arithmetic or enumeration type
/// \p T, as wire<T>::to writes it (wire.h: an enumeration as its underlying
/// type; floating point as __wire_store_float does). False for other types.
bool encodeScalar(ASTContext &C, QualType T, const APValue &V,
                  std::string &Out) {
  T = T.getCanonicalType().getUnqualifiedType();
  if (const auto *ET = T->getAs<EnumType>())
    T = ET->getDecl()->getIntegerType().getCanonicalType();
  if (T->isIntegerType()) {
    if (!V.isInt())
      return false;
    const llvm::APSInt &I = V.getInt();
    bool Unsigned = T->isBooleanType() || T->isUnsignedIntegerType();
    if (Unsigned ? I.isIntN(64) : I.isSignedIntN(64)) {
      Out += Unsigned ? 'u' : 'i';
      put8(Out,
           Unsigned ? I.getZExtValue() : (unsigned long long)I.getSExtValue());
      return true;
    }
    // 'I': the sign, the count of words, the magnitude's words, least
    // significant first.
    bool Negative = !Unsigned && I.isNegative();
    llvm::APInt M = I.zext(I.getBitWidth() + 1);
    if (Negative)
      M = -I.sext(I.getBitWidth() + 1);
    unsigned Words = (M.getActiveBits() + 63) / 64;
    M = M.zextOrTrunc(64 * Words);
    Out += 'I';
    Out += char(Negative);
    put8(Out, Words);
    for (unsigned W = 0; W != Words; ++W)
      put8(Out, M.extractBitsAsZExtValue(64, 64 * W));
    return true;
  }
  if (T->isRealFloatingType()) {
    if (!V.isFloat())
      return false;
    // In its own type: v = a * 2^e, 2^(d-1) <= a < 2^d.
    llvm::APFloat F = V.getFloat();
    const llvm::fltSemantics &LD = F.getSemantics();
    Out += 'f';
    unsigned char Sign = F.isNegative() ? 0x80 : 0;
    if (F.isNaN()) {
      Out += char(Sign | 2);
      return true;
    }
    if (F.isInfinity()) {
      Out += char(Sign | 1);
      return true;
    }
    Out += char(Sign);
    long long E = 0;
    unsigned long long Hi = 0, Lo = 0;
    if (!F.isZero()) {
      F.clearSign();
      int D = llvm::APFloat::semanticsPrecision(LD);
      E = llvm::ilogb(F) - (D - 1);
      llvm::APFloat A = llvm::scalbn(F, -E, llvm::APFloat::rmNearestTiesToEven);
      llvm::APSInt I(128, /*isUnsigned=*/true);
      bool Exact = false;
      A.convertToInteger(I, llvm::APFloat::rmTowardZero, &Exact);
      Hi = I.extractBitsAsZExtValue(64, 64);
      Lo = I.extractBitsAsZExtValue(64, 0);
    }
    put8(Out, (unsigned long long)E);
    put8(Out, Hi);
    put8(Out, Lo);
    return true;
  }
  return false;
}

/// A value of the arithmetic or enumeration type \p T from its
/// serialization (wire<T>::from), or false.
bool decodeScalar(ASTContext &C, QualType T, const Wire &W, APValue &V) {
  QualType U = T.getCanonicalType().getUnqualifiedType();
  if (const auto *ET = U->getAs<EnumType>())
    U = ET->getDecl()->getIntegerType().getCanonicalType();
  if (U->isRealFloatingType()) {
    if (W.Kind != 'f')
      return false;
    const llvm::fltSemantics &FS = C.getFloatTypeSemantics(U);
    bool Neg = W.FClass & 0x80;
    llvm::APFloat F(FS);
    switch (W.FClass & 0x7f) {
    case 1:
      F = llvm::APFloat::getInf(FS, Neg);
      break;
    case 2:
      F = llvm::APFloat::getQNaN(FS, Neg);
      break;
    default: {
      // Exact: the value came from a value of this type.
      llvm::APInt I(128, {W.Lo, W.Hi});
      F.convertFromAPInt(I, /*IsSigned=*/false,
                         llvm::APFloat::rmNearestTiesToEven);
      if (W.E > 20000 || W.E < -20000)
        return false;
      F = llvm::scalbn(F, int(W.E), llvm::APFloat::rmNearestTiesToEven);
      if (Neg)
        F.changeSign();
    }
    }
    V = APValue(F);
    return true;
  }
  if (!U->isIntegerType() || (W.Kind != 'i' && W.Kind != 'u' && W.Kind != 'I'))
    return false;
  unsigned Width = C.getIntWidth(U);
  bool Unsigned = !U->isSignedIntegerType();
  llvm::APSInt I;
  if (W.Kind == 'I') {
    llvm::APInt M = W.Mag.zext(std::max(Width, W.Mag.getBitWidth()) + 1);
    if (W.FClass & 0x80)
      M.negate();
    I = llvm::APSInt(M.trunc(Width), Unsigned);
  } else {
    // 'i' sign-extends, 'u' zero-extends (wire.h).
    I = llvm::APSInt(llvm::APInt(64, W.asU()), W.Kind == 'u');
    I = I.extOrTrunc(Width);
    I.setIsUnsigned(Unsigned);
  }
  if (U->isBooleanType())
    I = llvm::APSInt(llvm::APInt(Width, !I.isZero()), true);
  V = APValue(I);
  return true;
}

/// Element \p I of the array value \p V, or null past its end.
const APValue *arrayElement(const APValue &V, uint64_t I) {
  if (!V.isArray() || I >= V.getArraySize())
    return nullptr;
  return I < V.getArrayInitializedElts() ? &V.getArrayInitializedElt(I)
                                         : &V.getArrayFiller();
}

/// The data members a value of the class \p RD is made of, in order (an
/// unnamed bit-field is not one).
unsigned namedFields(const CXXRecordDecl *RD) {
  unsigned N = 0;
  for (const FieldDecl *F : RD->fields())
    N += !F->isUnnamedBitField();
  return N;
}

/// Values read and built as the compiler's own values, in C++, by what the
/// language says about their type: scalars,
/// enumerations, info, token sequences, arrays, and classes all of whose
/// bases and members are public, a list of the bases then the members in
/// order. The native side does the same (native_query.h __category_to and
/// __category_assign). False with an empty Error for any other T, whose
/// wire<T> is run.
class LibraryValues {
  SemaNative::DirectQuery &Q;
  ASTContext &C;

public:
  std::string Error;

  explicit LibraryValues(SemaNative::DirectQuery &Q) : Q(Q), C(Q.C) {}

  /// The encoded value V of type T.
  bool encode(QualType T, const APValue &V, std::string &Out) {
    T = T.getCanonicalType().getUnqualifiedType();
    if (T->isArithmeticType() || T->isEnumeralType())
      return encodeScalar(C, T, V, Out);
    if (C.hasSameType(T, C.MetaInfoTy)) {
      if (!V.isReflection())
        return false;
      Out += 'u';
      put8(Out, Q.handle(V));
      return true;
    }
    if (Q.N.isTokenSequence(T)) {
      const APValue *R = &V;
      if (R->isStruct() && R->getStructNumFields())
        R = &R->getStructField(0);
      if (!R->isReflection())
        return false;
      Out += 'u';
      put8(Out, Q.handle(*R));
      return true;
    }
    if (const auto *AT = C.getAsConstantArrayType(T)) {
      uint64_t N = AT->getZExtSize();
      list(Out, N);
      for (uint64_t I = 0; I != N; ++I) {
        const APValue *X = arrayElement(V, I);
        if (!X || !encode(AT->getElementType(), *X, Out))
          return false;
      }
      return true;
    }
    const CXXRecordDecl *RD = T->getAsCXXRecordDecl();
    if (!RD || RD->isUnion())
      return false;
    if (!Q.S.isStructuralClassByRule(T, Q.Loc))
      return encodeByInterface(T, V, Out);
    if (!V.isStruct())
      return false;
    list(Out, RD->getNumBases() + namedFields(RD));
    unsigned I = 0;
    for (const CXXBaseSpecifier &B : RD->bases())
      if (!encode(B.getType(), V.getStructBase(I++), Out))
        return false;
    for (const FieldDecl *F : RD->fields())
      if (!F->isUnnamedBitField() &&
          !encode(F->getType(), V.getStructField(F->getFieldIndex()), Out))
        return false;
    return true;
  }

  /// The value of type T that W encodes, for a T a constant of which can be
  /// reflected (reflect_constant).
  bool decode(QualType T, const Wire &W, APValue &V) {
    T = T.getCanonicalType().getUnqualifiedType();
    if (T->isIntegralOrEnumerationType() || T->isRealFloatingType())
      return decodeScalar(C, T, W, V);
    if (C.hasSameType(T, C.MetaInfoTy)) {
      if (W.Kind != 'u' && W.Kind != 'i')
        return false;
      if (!Q.N.reflectionFor(W.asU(), V)) {
        Error = StaleInfo;
        return false;
      }
      return true;
    }
    if (const auto *AT = C.getAsConstantArrayType(T)) {
      uint64_t N = AT->getZExtSize();
      if (W.Kind != 'l' || W.L.size() != N)
        return false;
      V = APValue(APValue::UninitArray(), N, N);
      for (uint64_t I = 0; I != N; ++I)
        if (!decode(AT->getElementType(), W.L[I], V.getArrayInitializedElt(I)))
          return false;
      return true;
    }
    const CXXRecordDecl *RD = T->getAsCXXRecordDecl();
    if (!RD || RD->isUnion())
      return false;
    if (!Q.S.isStructuralClassByRule(T, Q.Loc))
      return decodeByInterface(T, W, V);
    if (W.Kind != 'l' || W.L.size() != RD->getNumBases() + namedFields(RD))
      return false;
    V = APValue(APValue::UninitStruct(), RD->getNumBases(),
                std::distance(RD->field_begin(), RD->field_end()));
    unsigned I = 0;
    for (const CXXBaseSpecifier &B : RD->bases()) {
      if (!decode(B.getType(), W.L[I], V.getStructBase(I)))
        return false;
      ++I;
    }
    for (const FieldDecl *F : RD->fields())
      if (!F->isUnnamedBitField() &&
          !decode(F->getType(), W.L[I++], V.getStructField(F->getFieldIndex())))
        return false;
    return true;
  }

private:
  static void list(std::string &Out, uint64_t N) {
    Out += 'l';
    put8(Out, N);
  }

  // A type structural through its structural_interface: the value crosses
  // as r, its value of type R, and native code calls to_structural and
  // from_structural. On this side, as when the value is made a template
  // argument (extracting and reflecting it form one): to_structural(v) once
  // for a value not formed as one yet, from_structural(r) once for each r,
  // then recorded.

  /// r of the value V of type T: recorded when V was formed, else formed now.
  bool encodeByInterface(QualType T, const APValue &V, std::string &Out) {
    const ASTContext::StructuralInterfaceValue *SV =
        C.getStructuralInterfaceValue(T, V);
    if (!SV) {
      if (!usableInterface(T))
        return false;
      APValue W = V;
      if (!Q.S.formStructuralValue(T, W, Q.Loc, evaluator(), reporter()))
        return false;
      SV = C.getStructuralInterfaceValue(T, W);
      if (!SV)
        return false;
    }
    return encode(SV->StructuralType, SV->Structural, Out);
  }

  /// The value of type T whose r W encodes: from_structural(r).
  bool decodeByInterface(QualType T, const Wire &W, APValue &V) {
    const Sema::StructuralInterfaceInfo *SI = usableInterface(T);
    APValue R;
    if (!SI || !decode(SI->R, W, R))
      return false;
    return Q.S.formStructuralValueFromStructural(T, R, Q.Loc, evaluator(),
                                                 reporter(), V);
  }

  const Sema::StructuralInterfaceInfo *usableInterface(QualType T) {
    const Sema::StructuralInterfaceInfo *SI =
        Q.S.lookupStructuralInterface(T, Q.Loc);
    return SI && SI->Valid ? SI : nullptr;
  }

  std::function<bool(const Expr *, APValue &)> evaluator() {
    return [this](const Expr *E, APValue &Out) {
      sema::MandatedEvaluation R =
          sema::evaluateMandated(Q.S, E, Expr::ConstantExprKind::Normal);
      if (R.isConstant()) {
        Out = std::move(R.Val);
        return true;
      }
      Error = "a call of its 'std::meta::structural_interface' is not a "
              "constant expression";
      for (const PartialDiagnosticAt &N : R.Notes) {
        SmallString<128> Buf;
        N.second.EmitToString(Q.S.getDiagnostics(), Buf);
        Error += "; " + Buf.str().str();
      }
      return false;
    };
  }
  std::function<void(unsigned, QualType, StringRef, StringRef)> reporter() {
    return [this](unsigned Which, QualType Ty, StringRef A, StringRef B) {
      std::string TN = Ty.getAsString();
      switch (Which) {
      case 1:
        Error = "'std::meta::structural_interface<" + TN +
                ">::to_structural(from_structural(" + A.str() + "))' is " +
                B.str() + ", not " + A.str();
        break;
      case 3:
        Error = "a " + TN +
                " that holds memory allocated at compile time "
                "cannot be a constant object";
        break;
      default:
        Error = "'std::meta::structural_interface<" + TN + ">' cannot be used";
      }
    };
  }
};

} // namespace

namespace {
/// \p V, the value of the literal constant \p K, in the arithmetic type
/// \p T, by the rules of the compile-time gtl::literal_value (<gtl/tokens>
/// __lit::__as): a floating value is rounded to a floating T unless it is
/// out of its range; an integer goes to an integral T if it fits; a
/// floating value does not fit an integral T. False with \p Error otherwise.
bool convertLiteral(ASTContext &C, QualType T, const ReflectedConstant *K,
                    APValue &Res, std::string &Error) {
  QualType L = K ? K->getType() : QualType();
  if (L.isNull() || !L->isArithmeticType() || !T->isArithmeticType()) {
    Error = "cannot convert the literal: its type is not an arithmetic type";
    return false;
  }
  const char *DoesNotFit =
      "cannot convert the literal: its value does not fit the type";
  const APValue &V = K->getValue();
  if (T->isRealFloatingType()) {
    const llvm::fltSemantics &Sem = C.getFloatTypeSemantics(T);
    llvm::APFloat F(Sem);
    if (L->isRealFloatingType()) {
      F = V.getFloat();
      bool Lost;
      llvm::APFloat::opStatus St =
          F.convert(Sem, llvm::APFloat::rmNearestTiesToEven, &Lost);
      if (V.getFloat().isFinite() && (St & llvm::APFloat::opOverflow)) {
        Error = DoesNotFit;
        return false;
      }
    } else {
      F.convertFromAPInt(V.getInt(), V.getInt().isSigned(),
                         llvm::APFloat::rmNearestTiesToEven);
    }
    Res = APValue(F);
    return true;
  }
  if (L->isRealFloatingType()) {
    Error = "cannot convert a floating literal to an integral type";
    return false;
  }
  const llvm::APSInt &I = V.getInt();
  llvm::APSInt J = I.extOrTrunc(C.getIntWidth(T));
  J.setIsSigned(T->isSignedIntegerType());
  if (!llvm::APSInt::isSameValue(I, J)) {
    Error = DoesNotFit;
    return false;
  }
  Res = APValue(J);
  return true;
}

/// The type of the program that \p Text names, null if none; nothing is
/// diagnosed. native::info and native::token_sequence are, on this side, the
/// program's info and token_sequence.
QualType programType(Sema &S, SemaNative &N, StringRef Text) {
  DiagnosticsEngine &D = S.getDiagnostics();
  bool Suppressed = D.getSuppressAllDiagnostics();
  D.setSuppressAllDiagnostics(true);
  TypeResult TR =
      S.ParseTypeFromStringCallback(Text, "<native type>", SourceLocation());
  D.setSuppressAllDiagnostics(Suppressed);
  if (TR.isInvalid() || !TR.get())
    return QualType();
  QualType T = Sema::GetTypeFromParser(TR.get());
  const CXXRecordDecl *RD = T.isNull() ? nullptr : T->getAsCXXRecordDecl();
  const auto *NS = RD ? dyn_cast<NamespaceDecl>(RD->getDeclContext()) : nullptr;
  if (!RD || !RD->getIdentifier() || !NS || !NS->getIdentifier() ||
      NS->getName() != "native")
    return T;
  if (RD->getName() == "info")
    return S.Context.MetaInfoTy;
  if (RD->getName() == "token_sequence")
    if (CXXRecordDecl *TS = N.tokenSequenceClass())
      return S.Context.getCanonicalTagType(TS);
  return T;
}

/// reflect_constant(v) of the value \p V of type \p T.
bool reflectConstant(SemaNative::DirectQuery &Q, QualType T, const APValue &V,
                     APValue &R) {
  meta::DirectArg Args[] = {{Q.placeholder(T), V, nullptr}};
  return meta::evaluateDirect(Q.C, Q.Proxy,
                              Builtin::BI__builtin_meta_reflect_constant,
                              Q.C.MetaInfoTy, Q.Loc, Args, R, Q.Error);
}

/// extract<T>(r): __builtin_meta_extract(static_cast<T (*)()>(nullptr), r).
bool extractValue(SemaNative::DirectQuery &Q, QualType T, const APValue &R,
                  APValue &V) {
  ASTContext &C = Q.C;
  QualType FnPtr = C.getPointerType(
      C.getFunctionType(T, {}, FunctionProtoType::ExtProtoInfo()));
  meta::DirectArg Args[] = {{Q.placeholder(FnPtr),
                             APValue(APValue::LValueBase(), CharUnits::Zero(),
                                     APValue::NoLValuePath(),
                                     /*IsNullPtr=*/true),
                             nullptr},
                            Q.info(R)};
  return meta::evaluateDirect(C, Q.Proxy, Builtin::BI__builtin_meta_extract, T,
                              Q.Loc, Args, V, Q.Error);
}
} // namespace

namespace {
/// The answer to one query of the library's values (answerLibraryValue):
/// the value of type T read or built here, written to Out.
class LibraryValueQuery {
  SemaNative &N;
  SemaNative::DirectQuery &DQ;
  LibraryValues LV;
  QualType T;
  /// T as native code named it.
  StringRef TypeName;
  std::string &Out;

  bool fail(const Twine &Message) {
    Out = failedAnswer(Message);
    return true;
  }
  bool notStructural() {
    if (!LV.Error.empty())
      return fail(LV.Error);
    return fail("'" + TypeName + "' is not a structural type");
  }
  bool answer(StringRef Result) {
    Out = successfulAnswer(Result);
    return true;
  }
  bool answerInfo(const APValue &R) {
    DQ.Proxy.commitEffects();
    DQ.encInfo(R);
    return answer(DQ.Out.S);
  }

public:
  LibraryValueQuery(SemaNative &N, SemaNative::DirectQuery &DQ, QualType T,
                    StringRef TypeName, std::string &Out)
      : N(N), DQ(DQ), LV(DQ), T(T), TypeName(TypeName), Out(Out) {}

  /// gtl::literal_value<T>(token), T arithmetic: the literal's value as the
  /// compiler reads it (literal_of), in T. \p Kind is the argument's kind,
  /// a token's ("k").
  bool literalValue(StringRef Kind, const Wire &Token) {
    APValue Tok, R, Res;
    if (Kind != "k" || !N.reflectionFor(Token.asU(), Tok))
      return fail(StaleInfo);
    if (!literalOf(DQ, Tok, R))
      return fail(DQ.Error);
    const ReflectionValue &RV = R.getReflection();
    std::string Error;
    if (!convertLiteral(DQ.C, T, RV.isValue() ? RV.castAsConstant() : nullptr,
                        Res, Error))
      return fail(Error);
    std::string Enc;
    if (LV.encode(T, Res, Enc))
      return answer(Enc);
    return fail(LV.Error.empty() ? "the value cannot cross" : LV.Error);
  }

  /// extract<T>(r); \p Kind is the argument's kind, an info's ("h").
  bool extract(StringRef Kind, const Wire &Info) {
    APValue R, V;
    if (Kind != "h" || !N.reflectionFor(Info.asU(), R))
      return fail(StaleInfo);
    if (!extractValue(DQ, T, R, V))
      return fail(DQ.Error);
    std::string Enc;
    if (LV.encode(T, V, Enc))
      return answer(Enc);
    return notStructural();
  }

  /// reflect_constant(v), v encoded by its category (native_query.h
  /// __category_to).
  bool reflect(const Wire &Value) {
    APValue V, R;
    if (!LV.decode(T, Value, V))
      return notStructural();
    if (!reflectConstant(DQ, T, V, R))
      return fail(DQ.Error);
    return answerInfo(R);
  }

  /// reflect_constant_array(r): T is the element type; the elements as
  /// constants. False if \p Value is not a list.
  bool reflectArray(const Wire &Value) {
    if (Value.Kind != 'l')
      return false;
    std::vector<APValue> Infos;
    for (const Wire &X : Value.L) {
      APValue V, R;
      if (!LV.decode(T, X, V))
        return notStructural();
      if (!reflectConstant(DQ, T, V, R))
        return fail(DQ.Error);
      Infos.push_back(R);
    }
    meta::DirectArg AA[] = {DQ.info(APValue(ReflectionValue::makeType(T))),
                            DQ.array(DQ.C.MetaInfoTy, Infos),
                            DQ.integer(DQ.C.getSizeType(), Infos.size())};
    APValue R;
    if (!DQ.call(Builtin::BI__builtin_meta_reflect_constant_array, AA, R))
      return fail(DQ.Error);
    return answerInfo(R);
  }
};
} // namespace

/// extract<T>(r), reflect_constant(v), reflect_constant_array(r) and
/// gtl::literal_value<T>(t) for the formats the library defines: the value
/// read or built here, in C++. False (and nothing written) for another T: a
/// wire<T> the user wrote (or one not read here) is run.
bool SemaNative::answerLibraryValue(StringRef In, std::string &Out) {
  Wire Q;
  const char *P = In.data();
  if (!parseWire(P, In.data() + In.size(), Q) || Q.Kind != 'l' ||
      Q.L.size() != 3 || Q.L[0].Kind != 's')
    return false;
  StringRef Name = Q.L[0].S;
  const Wire &TA = Q.L[1], &VA = Q.L[2];
  if (TA.Kind != 'l' || TA.L.size() != 2 || TA.L[0].S != "s" ||
      VA.Kind != 'l' || VA.L.size() < 2 || !S.ParseTypeFromStringCallback)
    return false;
  StringRef TypeName = TA.L[1].S;
  QualType T = programType(S, *this, TypeName);
  if (T.isNull()) {
    Out = failedAnswer("'" + TypeName + "' is not a type of the program");
    return true;
  }
  DirectQuery DQ(S, *this, Frames.back().Loc, Frames.back().Source);
  LibraryValueQuery LQ(*this, DQ, T, TypeName, Out);
  // The value argument: { kind, value }.
  StringRef Kind = VA.L[0].S;
  const Wire &Value = VA.L.back();
  if (Name == "literal_value")
    return LQ.literalValue(Kind, VA.L[1]);
  if (Name == "extract")
    return LQ.extract(Kind, VA.L[1]);
  if (Kind != "v")
    return false;
  if (Name == "reflect_constant")
    return LQ.reflect(Value);
  if (Name == "reflect_constant_array")
    return LQ.reflectArray(Value);
  return false;
}

namespace {
/// Reads a reflection's handle into \p R; false if it is stale.
using ReadHandle = llvm::function_ref<bool(const Wire &, APValue &R)>;

/// The integer argument \p A ('i' or 'u'), of any width.
void decodeInteger(const Wire &A, QArg &X) {
  X.I = A.asI();
  X.U = A.asU();
  if (A.Kind != 'I') {
    X.Int = llvm::APSInt(llvm::APInt(64, X.U, X.K == 'i'), X.K == 'u');
    return;
  }
  // The sign, then the magnitude (wire.h).
  const llvm::APInt &Mag = A.Mag;
  llvm::APInt M = Mag.zext(Mag.getBitWidth() + 1);
  if (A.FClass & 0x80)
    M.negate();
  X.Int = llvm::APSInt(X.K == 'u' ? Mag : M, X.K == 'u');
  X.U = Mag.extractBitsAsZExtValue(64, 0);
  X.I = (long long)X.U;
}

/// The argument \p A of a query: { kind, value... }. False with \p Error
/// the message of the failed query.
bool decodeArgument(ASTContext &C, const Wire &A, ReadHandle Reflection,
                    QArg &X, std::string &Error) {
  Error = "malformed query";
  if (A.Kind != 'l' || A.L.empty() || A.L[0].Kind != 's')
    return false;
  StringRef K = A.L[0].S;
  if (K.size() != 1)
    return false;
  X.K = K[0];
  switch (X.K) {
  case 'h':
  case 'q':
  case 'k':
    if (A.L.size() != 2)
      return false;
    if (X.K != 'h' && A.L[1].asU() == 0) {
      // The null handle: an empty token_sequence, and the token past its
      // end (native_query.h __native_tokens_of, __native_token_of).
      X.R = APValue(
          ReflectionValue::makeTokenSequence(TokenSequence::createEmpty(C)));
      return true;
    }
    if (Reflection(A.L[1], X.R))
      return true;
    Error = X.K == 'h'
                ? StaleInfo
                : "a std::meta::native::" +
                      std::string(X.K == 'q' ? "token_sequence" : "token") +
                      " used after the native call that obtained it "
                      "ended";
    return false;
  case 'a':
    if (A.L.size() != 3)
      return false;
    if (Reflection(A.L[1], X.R) && Reflection(A.L[2], X.R2))
      return true;
    Error = StaleInfo;
    return false;
  case 's':
    if (A.L.size() != 2 || A.L[1].Kind != 's')
      return false;
    X.S = A.L[1].S;
    return true;
  case 'i':
  case 'u':
    if (A.L.size() != 2 ||
        (A.L[1].Kind != 'i' && A.L[1].Kind != 'u' && A.L[1].Kind != 'I'))
      return false;
    decodeInteger(A.L[1], X);
    return true;
  case 'l':
    if (A.L.size() != 2 || A.L[1].Kind != 'l')
      return false;
    for (const Wire &E : A.L[1].L) {
      APValue R;
      if (!Reflection(E, R)) {
        Error = StaleInfo;
        return false;
      }
      X.List.push_back(std::move(R));
    }
    return true;
  default:
    return false;
  }
}

/// The binding that answers the std::meta function \p Name: its own, the
/// builtin of the same name, or a type trait or transformation. Null if
/// native code cannot call it.
Binding bindingFor(ASTContext &C, StringRef Name) {
  const llvm::StringMap<Binding> &Custom = customBindings();
  if (auto It = Custom.find(Name); It != Custom.end())
    return It->second;
  if (unsigned ID = builtinID(C, ("__builtin_meta_" + Name).str()))
    return same(ID);
  if (std::optional<unsigned> K = meta::typeTraitKind(Name))
    return traitRow(*K);
  if (std::optional<unsigned> K = meta::typeTransformKind(Name))
    return transformRow(*K);
  return nullptr;
}
} // namespace

int SemaNative::answerQuery(StringRef In, std::string &Out) {
  Wire Q;
  const char *P = In.data();
  if (!parseWire(P, In.data() + In.size(), Q) || Q.Kind != 'l' || Q.L.empty() ||
      Q.L[0].Kind != 's') {
    Out = failedAnswer("malformed query");
    return 0;
  }
  if (Frames.empty()) {
    Out = failedAnswer("no native call is running");
    return 0;
  }
  StringRef Name = Q.L[0].S;
  // extract<T>, reflect_constant(v), reflect_constant_array: values of
  // structural types, read and built by the compiler.
  if (Name == "extract" || Name == "reflect_constant" ||
      Name == "reflect_constant_array" || Name == "literal_value") {
    if (!answerLibraryValue(In, Out))
      Out = failedAnswer("malformed query");
    return 0;
  }

  auto Reflection = [&](const Wire &W, APValue &R) {
    if (W.asU() == 0) {
      R = APValue(ReflectionValue());
      return true;
    }
    const APValue *V = reflectionOf(W.asU());
    if (V)
      R = *V;
    return V != nullptr;
  };
  SmallVector<QArg, 4> Args;
  for (const Wire &A : llvm::drop_begin(Q.L)) {
    QArg X;
    std::string Error;
    if (!decodeArgument(S.Context, A, Reflection, X, Error)) {
      Out = failedAnswer(Error);
      return 0;
    }
    Args.push_back(std::move(X));
  }

  std::string Shown =
      Name.starts_with(".")
          ? ("std::meta::access_context::" + Name.drop_front()).str()
          : ("std::meta::" + Name).str();
  Binding B = bindingFor(S.Context, Name);
  if (!B) {
    Out = failedAnswer("'" + Shown + "' is not available in native code");
    return 0;
  }
  const llvm::StringMap<RK> &Kinds = tableKinds();
  auto It = Kinds.find(Name);
  RK Kind = It != Kinds.end() ? It->second : RK::void_;

  DirectQuery DQ(S, *this, Frames.back().Loc, Frames.back().Source);
  if (!B(DQ, Args, Kind)) {
    Out = failedAnswer(DQ.Error.empty() ? "'" + Shown + "' failed"
                       : DQ.Error == NoMatchingCall
                           ? "no matching function for call to '" + Shown + "'"
                           : DQ.Error);
    return 0;
  }
  DQ.Proxy.commitEffects();
  Out = successfulAnswer(DQ.Out.S);
  return 0;
}

//===----------------------------------------------------------------------===//
// lookup, depends_on
//===----------------------------------------------------------------------===//

/// The reflection of the declaration \p ND.
static APValue reflectionOfDecl(ASTContext &C, NamedDecl *ND) {
  if (auto *TD = dyn_cast<TypeDecl>(ND))
    return APValue(ReflectionValue::makeType(C.getTypeDeclType(TD)));
  if (auto *TD = dyn_cast<TemplateDecl>(ND))
    return APValue(ReflectionValue::makeTemplate(TemplateName(TD)));
  if (isa<NamespaceDecl, NamespaceAliasDecl, TranslationUnitDecl>(ND))
    return APValue(ReflectionValue::makeNamespace(ND));
  if (auto *VD = dyn_cast<ValueDecl>(ND))
    return APValue(ReflectionValue::makeDeclaration(VD));
  return APValue();
}

/// The reflection of what the tokens \p Toks mean at \p DC when they are not
/// a qualified name: a type-id, else an id-expression; the null reflection
/// if they are neither. Nothing is diagnosed.
static bool lookupParsed(Sema &S, DeclContext *DC, SourceLocation Loc,
                         SmallVectorImpl<Token> &Toks, StringRef Text,
                         APValue &Result, std::string &Error) {
  sema::TokenInjectionHandler *H =
      S.TokenInjection().requireTokenInjectionHandler(Loc);
  if (!H) {
    Error = "no parser is available";
    return false;
  }
  S.getPreprocessor().relocateInjectedTokens(Toks, SourceRange(Loc),
                                             SrcMgr::ExpansionKind::Injection);
  InjectionContext IC;
  IC.Context = DC;
  IC.Loc = Loc;
  DiagnosticsEngine &Diags = S.getDiagnostics();
  bool Suppressed = Diags.getSuppressAllDiagnostics();
  Diags.setSuppressAllDiagnostics(true);
  llvm::scope_exit Restore(
      [&] { Diags.setSuppressAllDiagnostics(Suppressed); });
  llvm::SaveAndRestore NoTypos(S.DisableTypoCorrection, true);
  {
    DiagnosticErrorTrap Trap(Diags);
    InjectedResult R;
    if (H->ParseInjected(InjectedPosition::TypeId, Toks, IC, R) && R.Type &&
        !Trap.hasErrorOccurred()) {
      Result = APValue(ReflectionValue::makeType(R.Type->getType()));
      return true;
    }
  }
  DiagnosticErrorTrap Trap(Diags);
  Sema::ContextRAII Context(S, DC);
  EnterExpressionEvaluationContext Unevaluated(
      S, Sema::ExpressionEvaluationContext::Unevaluated);
  InjectedResult R;
  if (H->ParseInjected(InjectedPosition::Expression, Toks, IC, R) &&
      R.Expr.isUsable() && !Trap.hasErrorOccurred()) {
    Expr *E = R.Expr.get()->IgnoreParens();
    if (isa<OverloadExpr>(E)) {
      Error = ("cannot look up '" + Text + "': it names more than one entity")
                  .str();
      return false;
    }
    if (auto *DRE = dyn_cast<DeclRefExpr>(E)) {
      Result = reflectionOfDecl(S.Context, DRE->getDecl());
      if (!Result.isAbsent())
        return true;
    }
  }
  Result = APValue(ReflectionValue());
  return true;
}

/// What the template parameter named \p Name of \p Ctx names there, if
/// \p Ctx is a specialization made from a template (of a class, its partial
/// specialization, or a function; an explicit specialization has none): its
/// argument, as template_arguments_of reflects it. Absent otherwise.
static APValue templateParameterArgument(ASTContext &C, DeclContext *Ctx,
                                         DeclarationName Name) {
  const TemplateParameterList *Params = nullptr;
  ArrayRef<TemplateArgument> Args;
  if (auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(Ctx)) {
    if (CTSD->getTemplateSpecializationKind() == TSK_ExplicitSpecialization)
      return APValue();
    auto From = CTSD->getSpecializedTemplateOrPartial();
    if (auto *P = dyn_cast<ClassTemplatePartialSpecializationDecl *>(From)) {
      Params = P->getTemplateParameters();
      Args = CTSD->getTemplateInstantiationArgs().asArray();
    } else {
      Params = cast<ClassTemplateDecl *>(From)->getTemplateParameters();
      Args = CTSD->getTemplateArgs().asArray();
    }
  } else if (auto *FD = dyn_cast<FunctionDecl>(Ctx)) {
    FunctionTemplateDecl *FT = FD->getPrimaryTemplate();
    if (!FT ||
        FD->getTemplateSpecializationKind() == TSK_ExplicitSpecialization)
      return APValue();
    Params = FT->getTemplateParameters();
    Args = FD->getTemplateSpecializationArgs()->asArray();
  }
  if (!Params)
    return APValue();
  for (unsigned I = 0, E = Params->size(); I != E && I != Args.size(); ++I) {
    if (Params->getParam(I)->getDeclName() != Name)
      continue;
    ReflectionValue R;
    if (!meta::reflectTemplateArgument(C, Args[I], R))
      return APValue();
    return APValue(R);
  }
  return APValue();
}

/// Whether the scope \p DC has members to look up in: a name written in a
/// class is in its definition, complete or being defined, so a
/// specialization is instantiated, as a qualified name in it would be; a
/// class with no definition has none.
static bool hasMembersToFind(Sema &S, DeclContext *DC, SourceLocation Loc) {
  auto *RD = dyn_cast<CXXRecordDecl>(DC);
  return !RD || RD->hasDefinition() ||
         S.isCompleteType(Loc, S.Context.getCanonicalTagType(RD));
}

/// The unqualified lookup of \p R's name as if written at \p DC: the scope,
/// then the enclosing ones; in a function, its own declarations (a local
/// class) declared before \p Loc, the last one; after a specialization's
/// own members, its
/// template parameters. What a template parameter names (its argument) is
/// returned, \p R then empty; otherwise absent.
static APValue lookUpAsWritten(Sema &S, DeclContext *DC, SourceLocation Loc,
                               LookupResult &R) {
  APValue Param;
  for (DeclContext *Ctx = DC; Ctx && R.empty() && Param.isAbsent();
       Ctx = Ctx->getParent()) {
    if (isa<LinkageSpecDecl, ExportDecl>(Ctx))
      continue;
    if (!Ctx->isFunctionOrMethod()) {
      if (hasMembersToFind(S, Ctx, Loc))
        S.LookupQualifiedName(R, Ctx);
    } else {
      NamedDecl *Last = nullptr;
      for (Decl *D : Ctx->decls())
        if (auto *ND = dyn_cast<NamedDecl>(D);
            ND && ND->getDeclName() == R.getLookupName() &&
            (Loc.isInvalid() || S.getSourceManager().isBeforeInTranslationUnit(
                                    ND->getLocation(), Loc)))
          Last = ND;
      if (Last) {
        R.addDecl(Last);
        R.resolveKind();
      }
    }
    if (R.empty())
      Param = templateParameterArgument(S.Context, Ctx, R.getLookupName());
  }
  return Param;
}

/// In the tokens \p Toks of a type-id or an expression to be parsed at
/// \p DC, each name of a template parameter there (an identifier not after
/// '.', '->' or '::') as an entity token of its argument: the parser at
/// \p DC has no template parameter scope.
static void bindTemplateParameters(Sema &S, DeclContext *DC, SourceLocation Loc,
                                   SmallVectorImpl<Token> &Toks) {
  for (size_t I = 0; I != Toks.size(); ++I) {
    Token &T = Toks[I];
    if (T.isNot(tok::identifier) ||
        (I && Toks[I - 1].isOneOf(tok::period, tok::arrow, tok::coloncolon)))
      continue;
    LookupResult R(S, T.getIdentifierInfo(), Loc, Sema::LookupOrdinaryName);
    R.suppressDiagnostics();
    APValue Param = lookUpAsWritten(S, DC, Loc, R);
    if (!Param.isAbsent())
      T = TokenSequence::makeBoundToken(S.Context, S.Context.MetaInfoTy, Param,
                                        T.getLocation());
  }
}

/// The context \p Scope reflects, for a lookup: a namespace, a class or a
/// function; null for anything else.
static DeclContext *lookupContext(const APValue &Scope) {
  if (!Scope.isReflection())
    return nullptr;
  const ReflectionValue &RV = Scope.getReflection();
  if (RV.isNamespace())
    return const_cast<DeclContext *>(
        dyn_cast<DeclContext>(RV.castAsNamespace()));
  if (RV.isType())
    return RV.castAsType()->getAsCXXRecordDecl();
  if (RV.isDeclaration())
    return const_cast<DeclContext *>(
        dyn_cast<DeclContext>(RV.castAsDeclaration()));
  return nullptr;
}

/// Whether \p Toks are a qualified name: identifiers and '::' alternating,
/// the last an identifier.
static bool isQualifiedName(ArrayRef<Token> Toks) {
  bool WantName = true;
  for (const Token &T : Toks) {
    bool Colons = T.is(tok::coloncolon);
    if (!Colons && !(WantName && T.is(tok::identifier)))
      return false;
    WantName = Colons;
  }
  return !WantName && !Toks.empty();
}

/// Whether \p Part, a part of a qualified name given as text, is an
/// identifier.
static bool isIdentifierText(StringRef Part) {
  return !Part.empty() && !isDigit(Part[0]) && llvm::all_of(Part, [](char Ch) {
    return isAlphanumeric(Ch) || Ch == '_' || Ch == '$';
  });
}

/// The context in which the part after \p Found of a qualified name is
/// looked up: the namespace or class \p Found names, through an alias.
static DeclContext *contextNamedBy(NamedDecl *Found) {
  if (auto *NA = dyn_cast<NamespaceAliasDecl>(Found))
    return NA->getNamespace();
  if (auto *TD = dyn_cast<TypedefNameDecl>(Found))
    return TD->getUnderlyingType()->getAsCXXRecordDecl();
  return dyn_cast<DeclContext>(Found);
}

/// The lookup of the qualified name \p Parts (from the global namespace if
/// \p Global) as if written at \p DC: the first part as written there, each
/// other in what the part before it names. \p Name is the name as written,
/// for the errors.
static bool lookUpQualifiedName(Sema &S, DeclContext *DC, SourceLocation Loc,
                                bool Global, ArrayRef<StringRef> Parts,
                                StringRef Name, APValue &Result,
                                std::string &Error) {
  ASTContext &C = S.Context;
  auto NotAScope = [&](StringRef Part) {
    Error = ("cannot look up '" + Name + "': '" + Part +
             "' is not a namespace or class")
                .str();
    return false;
  };
  NamedDecl *Found = nullptr;
  for (size_t I = 0; I != Parts.size(); ++I) {
    LookupResult R(S, &C.Idents.get(Parts[I]), Loc, Sema::LookupOrdinaryName);
    R.suppressDiagnostics();
    if (I == 0 && !Global) {
      // As written in the scope: the scope, then the enclosing ones. In a
      // function, its own declarations (a local class) declared before the
      // call, the last one.
      APValue Param = lookUpAsWritten(S, DC, Loc, R);
      if (!Param.isAbsent()) {
        if (Parts.size() == 1) {
          Result = Param;
          return true;
        }
        // T::member: on in the class T names.
        const ReflectionValue &PR = Param.getReflection();
        Found = PR.isType() ? PR.castAsType()->getAsCXXRecordDecl() : nullptr;
        if (!Found)
          return NotAScope(Parts[0]);
        continue;
      }
    } else {
      DeclContext *In =
          I == 0 ? C.getTranslationUnitDecl() : contextNamedBy(Found);
      if (!In)
        return NotAScope(Parts[I - 1]);
      S.LookupQualifiedName(R, In);
    }
    if (R.empty()) {
      Result = APValue(ReflectionValue());
      return true;
    }
    if (R.isAmbiguous() || !R.isSingleResult()) {
      Error = ("cannot look up '" + Name + "': it names more than one entity")
                  .str();
      return false;
    }
    Found = R.getFoundDecl()->getUnderlyingDecl();
  }
  Result = reflectionOfDecl(C, Found);
  if (!Result.isAbsent())
    return true;
  Error =
      ("cannot look up '" + Name + "': it names nothing that can be reflected")
          .str();
  return false;
}

bool SemaNative::lookup(const APValue &Scope, StringRef Name,
                        const TokenSequence *Tokens, SourceLocation Loc,
                        APValue &Result, std::string &Error) {
  ASTContext &C = S.Context;
  DeclContext *DC = lookupContext(Scope);
  if (!DC) {
    Error = "cannot look up a name in the scope: it is not a namespace, class "
            "or function";
    return false;
  }
  if (Loc.isInvalid() && !Frames.empty())
    Loc = Frames.back().Loc;
  // Tokens that are a qualified name are looked up as their text is.
  std::string Spelled;
  SmallVector<Token, 16> Toks;
  bool IsName = true;
  if (Tokens) {
    Toks.assign(Tokens->tokens().begin(), Tokens->tokens().end());
    llvm::raw_string_ostream OS(Spelled);
    Tokens->print(OS, C);
    IsName = isQualifiedName(Toks);
    Name = Spelled;
  }
  Name = Name.trim();
  StringRef Whole = Name;
  bool Global = Name.consume_front("::");
  SmallVector<StringRef, 4> Parts;
  Name.split(Parts, "::");
  for (StringRef &P : Parts) {
    P = P.trim();
    IsName = IsName && isIdentifierText(P);
  }
  if (IsName)
    return lookUpQualifiedName(S, DC, Loc, Global, Parts, Name, Result, Error);
  // A type-id or an id-expression (std::vector<int>): parsed at the scope.
  if ((!Tokens && !lexTokenText(C, Whole, "<lookup>", Loc, Toks,
                                [](const StrayToken &) { return false; })) ||
      Toks.empty()) {
    Result = APValue(ReflectionValue());
    return true;
  }
  bindTemplateParameters(S, DC, Loc, Toks);
  return lookupParsed(S, DC, Loc, Toks, Whole, Result, Error);
}

void SemaNative::dependsOn(StringRef Path) {
  Preprocessor &PP = S.getPreprocessor();
  PPCallbacks *CB = PP.getPPCallbacks();
  if (!CB)
    return;
  // A file that is not there is not listed: a dependency file naming it
  // would make the compile out of date on every build.
  if (S.getSourceManager().getFileManager().getOptionalFileRef(Path))
    CB->ExternalFileDependency(Path);
  else
    CB->FileNotFound(Path);
}
