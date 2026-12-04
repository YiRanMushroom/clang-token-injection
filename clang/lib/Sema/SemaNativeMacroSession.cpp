//===--- SemaNativeMacroSession.cpp - Calls of native metafunctions -------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the session of one structured native call and the
// tin_api table. Ideas (not code) taken from ConstevalPlugin.cpp of
// brevzin/llvm-project, branch compiler-explorer/barry, commit 954c3daea842
// (clang/lib/AST/ConstevalPlugin.cpp:685-876): a thread-local current call
// saved and restored around each call, 1-based handle tables, strings owned
// for the call, the first failure reason kept.
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/SemaNativeMacro.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/Expr.h"
#include "clang/AST/TokenSequence.h"
#include "clang/AST/TokenSequenceLexing.h"
#include "clang/AST/Type.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Lex/PPCallbacks.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/DiagnosticCheckpoint.h"
#include "llvm/Support/ErrorHandling.h"
#include <cstring>

// The C interface, as native libraries see it (a resource header; it is
// plain C and includes only <stdint.h>).
#include "../Headers/token_injection_native.h"

using namespace clang;

//===----------------------------------------------------------------------===//
// The session
//===----------------------------------------------------------------------===//

static thread_local NativeMacroSession *CurrentSession = nullptr;

NativeMacroSession::NativeMacroSession(Preprocessor &PP, ASTContext &Ctx,
                                       SourceLocation CallLoc)
    : PP(PP), Ctx(Ctx), CallLoc(CallLoc), Previous(CurrentSession) {
  CurrentSession = this;
}

NativeMacroSession::~NativeMacroSession() { CurrentSession = Previous; }

NativeMacroSession &NativeMacroSession::current() {
  if (!CurrentSession)
    llvm::report_fatal_error("a native macro library called into the "
                             "compiler outside of a native call");
  return *CurrentSession;
}

uint32_t NativeMacroSession::addSequence(const TokenSequence *Seq) {
  Entries.push_back({Kind::Sequence, Seq, Token()});
  return Entries.size();
}

uint32_t NativeMacroSession::addToken(const Token &Tok) {
  Entries.push_back({Kind::Token, nullptr, Tok});
  return Entries.size();
}

uint32_t NativeMacroSession::addInfo(ReflectionValue R) {
  for (unsigned I = 0, N = Entries.size(); I != N; ++I)
    if (Entries[I].K == Kind::Info && Entries[I].Info == R)
      return I + 1;
  Entries.push_back({Kind::Info, nullptr, Token(), R, {}, {}});
  return Entries.size();
}

uint32_t NativeMacroSession::addArray(std::vector<ReflectionValue> Infos) {
  Entries.push_back({Kind::Array, nullptr, Token(), ReflectionValue(),
                     std::move(Infos), {}});
  return Entries.size();
}

std::vector<ReflectionValue> *NativeMacroSession::array(uint32_t H,
                                                        const char *Fn) {
  if (H == 0 || H > Entries.size() || Entries[H - 1].K != Kind::Array) {
    failMisuse(Twine(Fn) + ": " + Twine(H) + " is not a valid array handle");
    return nullptr;
  }
  return &Entries[H - 1].Infos;
}

uint32_t NativeMacroSession::addList(std::vector<ListElement> Elements) {
  Entry E{Kind::List, nullptr, Token(), ReflectionValue(), {}, {}};
  E.List = std::move(Elements);
  Entries.push_back(std::move(E));
  return Entries.size();
}

std::vector<NativeMacroSession::ListElement> *
NativeMacroSession::list(uint32_t H, const char *Fn) {
  if (H == 0 || H > Entries.size() || Entries[H - 1].K != Kind::List) {
    failMisuse(Twine(Fn) + ": " + Twine(H) + " is not a valid list handle");
    return nullptr;
  }
  return &Entries[H - 1].List;
}

/// The kind as the GCC implementation names it in "is not a valid <kind>
/// handle".
static const char *kindName(NativeMacroSession::Kind K) {
  switch (K) {
  case NativeMacroSession::Kind::Sequence:
    return "token sequence";
  case NativeMacroSession::Kind::Token:
    return "token";
  case NativeMacroSession::Kind::Info:
    return "reflection";
  case NativeMacroSession::Kind::Array:
    return "array";
  case NativeMacroSession::Kind::List:
    return "list";
  }
  llvm_unreachable("unknown handle kind");
}

const TokenSequence **NativeMacroSession::sequence(uint32_t H,
                                                   const char *Fn) {
  if (H == 0 || H > Entries.size() || Entries[H - 1].K != Kind::Sequence) {
    failMisuse(Twine(Fn) + ": " + Twine(H) + " is not a valid " +
               kindName(Kind::Sequence) + " handle");
    return nullptr;
  }
  return &Entries[H - 1].Seq;
}

const Token *NativeMacroSession::token(uint32_t H, const char *Fn) {
  if (H == 0 || H > Entries.size() || Entries[H - 1].K != Kind::Token) {
    failMisuse(Twine(Fn) + ": " + Twine(H) + " is not a valid " +
               kindName(Kind::Token) + " handle");
    return nullptr;
  }
  return &Entries[H - 1].Tok;
}

const ReflectionValue *NativeMacroSession::info(uint32_t H, const char *Fn) {
  if (H == 0 || H > Entries.size() || Entries[H - 1].K != Kind::Info) {
    failMisuse(Twine(Fn) + ": " + Twine(H) + " is not a valid " +
               kindName(Kind::Info) + " handle");
    return nullptr;
  }
  return &Entries[H - 1].Info;
}

const char *NativeMacroSession::ownString(StringRef S) {
  char *P = Strings.Allocate<char>(S.size() + 1);
  std::memcpy(P, S.data(), S.size());
  P[S.size()] = '\0';
  return P;
}

bool NativeMacroSession::failMeta(const Twine &Why) {
  LastError = Why.str();
  return false;
}

bool NativeMacroSession::failMisuse(const Twine &Why) {
  LastError = Why.str();
  if (!Misuse)
    Misuse = *LastError;
  return false;
}

bool NativeMacroSession::diagnoseAt(uint32_t T, const char *Msg,
                                    DiagnosticsEngine::Level Level,
                                    const char *Fn) {
  const Token *Tok = token(T, Fn);
  if (!Tok)
    return false;
  // As std::meta::error_at: where the token was written in a source file,
  // otherwise at the call.
  SourceManager &SM = PP.getSourceManager();
  SourceLocation Loc = Tok->getLocation();
  if (Loc.isInvalid() ||
      !SM.getFileEntryRefForID(SM.getFileID(SM.getSpellingLoc(Loc))))
    Loc = CallLoc;
  DiagnosticsEngine &Diags = PP.getDiagnostics();
  unsigned ID;
  switch (Level) {
  case DiagnosticsEngine::Error:
    ID = Diags.getCustomDiagID(DiagnosticsEngine::Error, "%0");
    break;
  case DiagnosticsEngine::Warning:
    ID = Diags.getCustomDiagID(DiagnosticsEngine::Warning, "%0");
    break;
  default:
    ID = Diags.getCustomDiagID(DiagnosticsEngine::Note, "%0");
    break;
  }
  Diags.Report(Loc, ID) << StringRef(Msg ? Msg : "");
  return true;
}

NativeMacroSession::Outcome
NativeMacroSession::callStructured(void *Fn, const TokenSequence *Args,
                                   const TokenSequence *&Result,
                                   std::string &Message) {
  uint32_t ArgsH = addSequence(Args);
  tin_seq ResultH = 0;
  // The first error reported while the function runs fails the call.
  std::optional<std::string> FirstError;
  tin_result R;
  {
    DiagnosticCheckpoint Held(PP.getDiagnostics());
    R = reinterpret_cast<tin_native_fn *>(Fn)(api(), ArgsH, &ResultH);
    for (const StoredDiagnostic &D : Held.held())
      if (D.getLevel() >= DiagnosticsEngine::Error) {
        FirstError = D.getMessage().str();
        break;
      }
    Held.release();
  }
  if (Misuse) {
    Message = *Misuse;
    return Outcome::InvalidHandle;
  }
  if (!R.ok) {
    Message = R.text ? R.text : "the native function reported a failure";
    return Outcome::Failure;
  }
  if (FirstError) {
    Message = *FirstError;
    return Outcome::Failure;
  }
  if (ResultH == 0) {
    Result = TokenSequence::createEmpty(Ctx);
    return Outcome::Success;
  }
  if (ResultH > Entries.size() || Entries[ResultH - 1].K != Kind::Sequence) {
    Message = std::to_string(ResultH);
    return Outcome::BadResult;
  }
  Result = Entries[ResultH - 1].Seq;
  return Outcome::Success;
}

//===----------------------------------------------------------------------===//
// The callbacks
//===----------------------------------------------------------------------===//

namespace {

NativeMacroSession &session() { return NativeMacroSession::current(); }

/// A member of a later ticket: fails with the meaning of std::meta.
int32_t notYet(const char *Fn) {
  session().failMeta(Twine(Fn) + " is not supported yet");
  return 0;
}

uint32_t seqSize(tin_seq S) {
  const TokenSequence **P = session().sequence(S, "seq_size");
  return P ? (*P)->size() : 0;
}

tin_token seqAt(tin_seq S, uint32_t I) {
  NativeMacroSession &Sess = session();
  const TokenSequence **P = Sess.sequence(S, "seq_at");
  if (!P)
    return 0;
  if (I >= (*P)->size()) {
    Sess.failMeta("seq_at: index " + Twine(I) + " is out of range (size " +
                  Twine((*P)->size()) + ")");
    return 0;
  }
  Token Tok = (*P)->tokens()[I];
  return Sess.addToken(Tok);
}

int32_t tokenKind(tin_token T) {
  const Token *Tok = session().token(T, "token_kind");
  if (!Tok)
    return -1;
  tok::TokenKind K = Tok->getKind();
  if (tok::isAnnotation(K))
    return TIN_TOKEN_ANNOTATION;
  if (K == tok::identifier || K == tok::raw_identifier)
    return TIN_TOKEN_IDENTIFIER;
  if (tok::isLiteral(K))
    return TIN_TOKEN_LITERAL;
  if (tok::getPunctuatorSpelling(K))
    return TIN_TOKEN_PUNCTUATOR;
  if (tok::getKeywordSpelling(K))
    return TIN_TOKEN_KEYWORD;
  return TIN_TOKEN_UNKNOWN;
}

const char *tokenSpelling(tin_token T) {
  NativeMacroSession &Sess = session();
  const Token *Tok = Sess.token(T, "token_spelling");
  if (!Tok || Tok->isAnnotation())
    return nullptr;
  return Sess.ownString(TokenSequence::spelling(*Tok));
}

// The reflection of an entity token; 0 for any other token.
tin_info tokenEntity(tin_token T) {
  NativeMacroSession &Sess = session();
  const Token *Tok = Sess.token(T, "token_entity");
  if (!Tok || !TokenSequence::isEntityToken(*Tok))
    return 0;
  return Sess.addInfo(
      TokenSequence::getBoundValue(*Tok)->getAPValueResult().getReflection());
}

const char *tokenValueText(tin_token T) {
  session().token(T, "token_value_text");
  return nullptr;
}

// Reflection level (NAT-REFL): the evaluation of the native_call answers,
// with the semantics of std::meta; a failed precondition is a failure of the
// callback (last_error "type_of: reflection does not have a type"), not of
// the call.
std::optional<NativeQueryResult> ask(tin_info H, NativeQuery Q,
                                     const char *Fn) {
  NativeMacroSession &Sess = session();
  const ReflectionValue *R = Sess.info(H, Fn);
  if (!R)
    return std::nullopt;
  NativeReflectionQueries *Queries = Sess.getQueries();
  if (!Queries) {
    Sess.failMeta(Twine(Fn) + ": no evaluation answers reflection queries");
    return std::nullopt;
  }
  NativeQueryResult Res = Queries->query(Q, *R);
  if (!Res.Ok) {
    Sess.failMeta(Twine(Fn) + ": " + Res.Error);
    return std::nullopt;
  }
  return Res;
}
int32_t pred(tin_info R, NativeQuery Q, const char *Fn) {
  std::optional<NativeQueryResult> Res = ask(R, Q, Fn);
  return Res && Res->Bool;
}
tin_info infoQuery(tin_info R, NativeQuery Q, const char *Fn) {
  std::optional<NativeQueryResult> Res = ask(R, Q, Fn);
  return Res ? session().addInfo(Res->Info) : 0;
}
const char *stringQuery(tin_info R, NativeQuery Q, const char *Fn) {
  std::optional<NativeQueryResult> Res = ask(R, Q, Fn);
  return Res ? session().ownString(Res->String) : nullptr;
}
uint32_t membersQuery(tin_info R, tin_info *Out, uint32_t Cap, NativeQuery Q,
                      const char *Fn) {
  std::optional<NativeQueryResult> Res = ask(R, Q, Fn);
  if (!Res)
    return UINT32_MAX;
  uint32_t N = Res->Infos.size();
  for (uint32_t I = 0; I != N && I != Cap; ++I)
    Out[I] = session().addInfo(Res->Infos[I]);
  return N;
}

const char *identifierOf(tin_info R) {
  return stringQuery(R, NativeQuery::IdentifierOf, "identifier_of");
}
const char *displayStringOf(tin_info R) {
  return stringQuery(R, NativeQuery::DisplayStringOf, "display_string_of");
}
int32_t hasIdentifier(tin_info R) {
  return pred(R, NativeQuery::HasIdentifier, "has_identifier");
}
int32_t isType(tin_info R) { return pred(R, NativeQuery::IsType, "is_type"); }
int32_t isClassType(tin_info R) {
  return pred(R, NativeQuery::IsClassType, "is_class_type");
}
int32_t isNamespace(tin_info R) {
  return pred(R, NativeQuery::IsNamespace, "is_namespace");
}
int32_t isFunction(tin_info R) {
  return pred(R, NativeQuery::IsFunction, "is_function");
}
int32_t isVariable(tin_info R) {
  return pred(R, NativeQuery::IsVariable, "is_variable");
}
int32_t isNonstaticDataMember(tin_info R) {
  return pred(R, NativeQuery::IsNonstaticDataMember,
              "is_nonstatic_data_member");
}
int32_t isClassMember(tin_info R) {
  return pred(R, NativeQuery::IsClassMember, "is_class_member");
}
tin_info typeOf(tin_info R) {
  return infoQuery(R, NativeQuery::TypeOf, "type_of");
}
tin_info parentOf(tin_info R) {
  return infoQuery(R, NativeQuery::ParentOf, "parent_of");
}
tin_info dealias(tin_info R) {
  return infoQuery(R, NativeQuery::Dealias, "dealias");
}
uint32_t membersOf(tin_info R, tin_info *Out, uint32_t Cap) {
  return membersQuery(R, Out, Cap, NativeQuery::MembersOf, "members_of");
}
uint32_t nonstaticDataMembersOf(tin_info R, tin_info *Out, uint32_t Cap) {
  return membersQuery(R, Out, Cap, NativeQuery::NonstaticDataMembersOf,
                      "nonstatic_data_members_of");
}

tin_seq seqNew() {
  NativeMacroSession &Sess = session();
  return Sess.addSequence(TokenSequence::createEmpty(Sess.getASTContext()));
}

int32_t append(NativeMacroSession &Sess, tin_seq S, ArrayRef<Token> Toks,
               const char *Fn) {
  const TokenSequence **P = Sess.sequence(S, Fn);
  if (!P)
    return 0;
  ASTContext &Ctx = Sess.getASTContext();
  *P = TokenSequence::concat(Ctx, *P, TokenSequence::create(Ctx, Toks));
  return 1;
}

int32_t seqAppendText(tin_seq S, const char *Text) {
  NativeMacroSession &Sess = session();
  if (!Sess.sequence(S, "seq_append_text"))
    return 0;
  // As the GCC implementation: no text appends nothing.
  if (!Text)
    return 1;
  // Lexed like tokenize, located at the call; a stray token is an error
  // there (which fails the call) and is dropped; 0 then.
  SmallVector<Token, 16> Toks;
  ASTContext &C = Sess.getASTContext();
  SourceLocation Loc = Sess.getCallLoc();
  bool Stray = false;
  lexTokenText(C, Text, "<native macro text>", Loc, Toks,
               [&](const StrayToken &T) {
                 C.getDiagnostics().Report(Loc, diag::err_ti_stray_token)
                     << T.Unterminated << T.Text;
                 Stray = true;
                 return true;
               });
  return append(Sess, S, Toks, "seq_append_text") && !Stray;
}

// An entity token for the reflection, at the call (what \(r) makes).
int32_t seqAppendEntity(tin_seq S, tin_info R) {
  NativeMacroSession &Sess = session();
  const ReflectionValue *Info = Sess.info(R, "seq_append_entity");
  if (!Sess.sequence(S, "seq_append_entity") || !Info)
    return 0;
  ASTContext &C = Sess.getASTContext();
  Token T = TokenSequence::makeBoundToken(C, C.MetaInfoTy, APValue(*Info),
                                          Sess.getCallLoc());
  return append(Sess, S, T, "seq_append_entity");
}

int32_t seqAppendSeq(tin_seq S, tin_seq Other) {
  NativeMacroSession &Sess = session();
  const TokenSequence **O = Sess.sequence(Other, "seq_append_seq");
  if (!O)
    return 0;
  const TokenSequence *OtherSeq = *O;
  const TokenSequence **P = Sess.sequence(S, "seq_append_seq");
  if (!P)
    return 0;
  *P = TokenSequence::concat(Sess.getASTContext(), *P, OtherSeq);
  return 1;
}

int32_t seqAppendToken(tin_seq S, tin_token T) {
  NativeMacroSession &Sess = session();
  const Token *Tok = Sess.token(T, "seq_append_token");
  if (!Tok)
    return 0;
  Token Copy = *Tok;
  return append(Sess, S, Copy, "seq_append_token");
}

const char *lastError() { return session().lastError(); }

int32_t errorAt(tin_token T, const char *Msg) {
  return session().diagnoseAt(T, Msg, DiagnosticsEngine::Error, "error_at");
}
int32_t warningAt(tin_token T, const char *Msg) {
  return session().diagnoseAt(T, Msg, DiagnosticsEngine::Warning,
                              "warning_at");
}
int32_t noteAt(tin_token T, const char *Msg) {
  return session().diagnoseAt(T, Msg, DiagnosticsEngine::Note, "note_at");
}

// A dependency of the translation unit, as given (as in the GCC
// implementation); nothing for a null or empty path.
int32_t dependOnFile(const char *Path) {
  if (Path && *Path)
    if (PPCallbacks *CB = session().getPreprocessor().getPPCallbacks())
      CB->ExternalFileDependency(Path);
  return 1;
}

// invoke, invoke_info and arrays (NAT-INVOKE): the evaluation of the
// native_call builds and evaluates the call (NativeReflectionQueries::invoke);
// a failure is a failure of the callback with the message in last_error.
tin_value toTin(const NativeMacroSession::ListElement &E) {
  tin_value V = tin_value();
  V.kind = E.Kind;
  V.handle = E.Handle;
  switch (E.Kind) {
  case TIN_VALUE_UINT:
    V.v.u = E.U;
    break;
  case TIN_VALUE_DOUBLE:
    V.v.d = E.D;
    break;
  case TIN_VALUE_STRING:
    V.v.s = E.S;
    break;
  default:
    V.v.i = E.I;
    break;
  }
  return V;
}

/// Copies \p V into \p Out for a list: a string is copied at once, a handle
/// must be valid (the GCC implementation's native_value_copy).
bool copyValue(NativeMacroSession &Sess, const tin_value &V,
               NativeMacroSession::ListElement &Out, const char *Fn) {
  Out = NativeMacroSession::ListElement();
  Out.Kind = V.kind;
  Out.Handle = V.handle;
  switch (V.kind) {
  case TIN_VALUE_STRING:
    Out.S = V.v.s ? Sess.ownString(V.v.s) : nullptr;
    return true;
  case TIN_VALUE_INFO:
    return Sess.info(V.handle, Fn) != nullptr;
  case TIN_VALUE_ARRAY:
    return Sess.array(V.handle, Fn) != nullptr;
  case TIN_VALUE_LIST:
    return Sess.list(V.handle, Fn) != nullptr;
  case TIN_VALUE_UINT:
    Out.U = V.v.u;
    return true;
  case TIN_VALUE_DOUBLE:
    Out.D = V.v.d;
    return true;
  case TIN_VALUE_NONE:
  case TIN_VALUE_INT:
  case TIN_VALUE_BOOL:
  case TIN_VALUE_ACCESS:
    Out.I = V.v.i;
    return true;
  default:
    return Sess.failMeta(Twine(Fn) + ": unknown value kind " +
                         Twine(V.kind));
  }
}

bool toNative(NativeMacroSession &Sess, const tin_value &V, NativeValue &Out,
              const char *Fn) {
  switch (V.kind) {
  case TIN_VALUE_INFO: {
    const ReflectionValue *R = Sess.info(V.handle, Fn);
    if (!R)
      return false;
    Out.K = NativeValue::Info;
    Out.R = *R;
    return true;
  }
  case TIN_VALUE_INT:
    Out.K = NativeValue::Int;
    Out.I = V.v.i;
    return true;
  case TIN_VALUE_UINT:
    Out.K = NativeValue::UInt;
    Out.U = V.v.u;
    return true;
  case TIN_VALUE_DOUBLE:
    Out.K = NativeValue::Double;
    Out.D = V.v.d;
    return true;
  case TIN_VALUE_BOOL:
    Out.K = NativeValue::Bool;
    Out.I = V.v.i != 0;
    return true;
  case TIN_VALUE_STRING:
    Out.K = NativeValue::String;
    Out.S = V.v.s ? V.v.s : "";
    return true;
  case TIN_VALUE_ARRAY: {
    std::vector<ReflectionValue> *A = Sess.array(V.handle, Fn);
    if (!A)
      return false;
    Out.K = NativeValue::Array;
    Out.Infos = *A;
    return true;
  }
  case TIN_VALUE_ACCESS:
    Out.K = NativeValue::Access;
    Out.I = V.v.i;
    return true;
  case TIN_VALUE_LIST: {
    std::vector<NativeMacroSession::ListElement> *L = Sess.list(V.handle, Fn);
    if (!L)
      return false;
    std::vector<NativeMacroSession::ListElement> Elements = *L;
    Out.K = NativeValue::List;
    for (const NativeMacroSession::ListElement &E : Elements) {
      NativeValue X;
      if (!toNative(Sess, toTin(E), X, Fn))
        return false;
      Out.Elements.push_back(std::move(X));
    }
    return true;
  }
  default:
    return Sess.failMeta(Twine(Fn) + ": unknown value kind " +
                         Twine(V.kind));
  }
}

void fromNative(NativeMacroSession &Sess, NativeValue &V, tin_value *Out) {
  *Out = tin_value();
  switch (V.K) {
  case NativeValue::None:
    Out->kind = TIN_VALUE_NONE;
    break;
  case NativeValue::Info:
    Out->kind = TIN_VALUE_INFO;
    Out->handle = Sess.addInfo(V.R);
    break;
  case NativeValue::Int:
    Out->kind = TIN_VALUE_INT;
    Out->v.i = V.I;
    break;
  case NativeValue::UInt:
    Out->kind = TIN_VALUE_UINT;
    Out->v.u = V.U;
    break;
  case NativeValue::Double:
    Out->kind = TIN_VALUE_DOUBLE;
    Out->v.d = V.D;
    break;
  case NativeValue::Bool:
    Out->kind = TIN_VALUE_BOOL;
    Out->v.i = V.I;
    break;
  case NativeValue::String:
    Out->kind = TIN_VALUE_STRING;
    Out->v.s = V.IsNull ? nullptr : Sess.ownString(V.S);
    break;
  case NativeValue::Array: {
    // The handles of the elements exist when the array is read.
    for (ReflectionValue R : V.Infos)
      Sess.addInfo(R);
    Out->kind = TIN_VALUE_ARRAY;
    Out->handle = Sess.addArray(std::move(V.Infos));
    break;
  }
  case NativeValue::Access:
    Out->kind = TIN_VALUE_ACCESS;
    Out->v.i = V.I;
    break;
  case NativeValue::List: {
    std::vector<NativeMacroSession::ListElement> Elements;
    for (NativeValue &X : V.Elements) {
      tin_value T;
      fromNative(Sess, X, &T);
      NativeMacroSession::ListElement E;
      copyValue(Sess, T, E, "list");
      Elements.push_back(E);
    }
    Out->kind = TIN_VALUE_LIST;
    Out->handle = Sess.addList(std::move(Elements));
    break;
  }
  }
}

int32_t invokeCommon(const ReflectionValue *Fn, StringRef Name,
                     const tin_value *Args, uint32_t NArgs, tin_value *Out,
                     const char *What) {
  NativeMacroSession &Sess = session();
  if (!Out || (NArgs && !Args)) {
    Sess.failMisuse(Twine(What) + ": a null pointer for the arguments or "
                                  "the result");
    return 0;
  }
  std::vector<NativeValue> Vals(NArgs);
  for (uint32_t I = 0; I != NArgs; ++I)
    if (!toNative(Sess, Args[I], Vals[I], What))
      return 0;
  NativeReflectionQueries *Queries = Sess.getQueries();
  if (!Queries) {
    Sess.failMeta(Twine(What) + ": no evaluation answers invoke here");
    return 0;
  }
  NativeValue Result;
  std::string Error;
  if (!Queries->invoke(Fn, Name, Vals, Result, Error)) {
    Sess.failMeta(Error);
    return 0;
  }
  fromNative(Sess, Result, Out);
  return 1;
}

int32_t invoke(const char *Name, const tin_value *Args, uint32_t NArgs,
               tin_value *Out) {
  if (!Name) {
    session().failMisuse("invoke: the name is a null pointer");
    return 0;
  }
  return invokeCommon(nullptr, Name, Args, NArgs, Out, "invoke");
}

int32_t invokeInfo(tin_info Fn, const tin_value *Args, uint32_t NArgs,
                   tin_value *Out) {
  const ReflectionValue *R = session().info(Fn, "invoke_info");
  if (!R)
    return 0;
  ReflectionValue F = *R;
  return invokeCommon(&F, "", Args, NArgs, Out, "invoke_info");
}

uint32_t arraySize(tin_array A) {
  std::vector<ReflectionValue> *Infos = session().array(A, "array_size");
  return Infos ? Infos->size() : 0;
}

tin_info arrayAt(tin_array A, uint32_t I) {
  NativeMacroSession &Sess = session();
  std::vector<ReflectionValue> *Infos = Sess.array(A, "array_at");
  if (!Infos)
    return 0;
  if (I >= Infos->size()) {
    Sess.failMeta("array_at: index out of range");
    return 0;
  }
  ReflectionValue R = (*Infos)[I];
  return Sess.addInfo(R);
}

tin_array arrayNew() { return session().addArray({}); }

int32_t arrayAppend(tin_array A, tin_info R) {
  NativeMacroSession &Sess = session();
  const ReflectionValue *Info = Sess.info(R, "array_append");
  std::vector<ReflectionValue> *Infos = Sess.array(A, "array_append");
  if (!Info || !Infos)
    return 0;
  Infos->push_back(*Info);
  return 1;
}

// Lists and value tokens (NAT-WIRE): values of wire types cross as lists;
// the evaluation of the native_call converts them (NativeReflectionQueries).
tin_list listNew() { return session().addList(); }

int32_t listAppend(tin_list L, const tin_value *V) {
  NativeMacroSession &Sess = session();
  if (!Sess.list(L, "list_append"))
    return 0;
  NativeMacroSession::ListElement E;
  if (!V || !copyValue(Sess, *V, E, "list_append"))
    return 0;
  Sess.list(L, "list_append")->push_back(E);
  return 1;
}

uint32_t listSize(tin_list L) {
  std::vector<NativeMacroSession::ListElement> *Elements =
      session().list(L, "list_size");
  return Elements ? Elements->size() : 0;
}

int32_t listAt(tin_list L, uint32_t I, tin_value *Out) {
  NativeMacroSession &Sess = session();
  if (Out)
    *Out = tin_value();
  std::vector<NativeMacroSession::ListElement> *Elements =
      Sess.list(L, "list_at");
  if (!Elements || !Out)
    return 0;
  if (I >= Elements->size()) {
    Sess.failMeta("list_at: index out of range");
    return 0;
  }
  *Out = toTin((*Elements)[I]);
  return 1;
}

// The value of a value token: INT, UINT, BOOL, DOUBLE for a scalar (also
// from the entity token of a constant, \(std::meta::reflect_constant (v))),
// LIST for a wire token (\(std::meta::wire_token (v))).
int32_t tokenValue(tin_token T, tin_value *Out) {
  NativeMacroSession &Sess = session();
  if (Out)
    *Out = tin_value();
  const Token *Tok = Sess.token(T, "token_value");
  if (!Tok || !Out)
    return 0;
  if (const CallExpr *Wire = TokenSequence::getWireCall(*Tok)) {
    const ConstantExpr *Enc = TokenSequence::getWireEncoding(Wire);
    NativeReflectionQueries *Queries = Sess.getQueries();
    NativeValue V;
    std::string Error = "token_value: cannot read the wire encoding";
    if (!Enc || !Queries ||
        !Queries->readWireEncoding(Enc->getAPValueResult().getReflection(), V,
                                   Error)) {
      Sess.failMeta(Error);
      return 0;
    }
    fromNative(Sess, V, Out);
    return 1;
  }
  if (const ConstantExpr *CE = TokenSequence::getBoundValue(*Tok)) {
    APValue V = CE->getAPValueResult();
    QualType Ty = CE->getType();
    if (V.isReflection() && V.getReflection().isValue()) {
      const ReflectedConstant *RC = V.getReflection().castAsConstant();
      Ty = RC->getType();
      V = RC->getValue();
    }
    if (V.isInt()) {
      if (Ty->isBooleanType()) {
        Out->kind = TIN_VALUE_BOOL;
        Out->v.i = V.getInt().getBoolValue();
      } else if (V.getInt().isUnsigned()) {
        Out->kind = TIN_VALUE_UINT;
        Out->v.u = V.getInt().getZExtValue();
      } else {
        Out->kind = TIN_VALUE_INT;
        Out->v.i = V.getInt().getExtValue();
      }
      return 1;
    }
    if (V.isFloat()) {
      bool LosesInfo;
      llvm::APFloat F = V.getFloat();
      F.convert(llvm::APFloat::IEEEdouble(),
                llvm::APFloat::rmNearestTiesToEven, &LosesInfo);
      Out->kind = TIN_VALUE_DOUBLE;
      Out->v.d = F.convertToDouble();
      return 1;
    }
  }
  Sess.failMeta("token_value: not a value token of a scalar or wire type");
  return 0;
}

// A value token of the type TYPE with the value V, at the call: a wire type
// from a LIST (decoded now: a mismatch fails here), an arithmetic or
// enumeration type from a scalar.
int32_t seqAppendValue(tin_seq S, tin_info Type, const tin_value *V) {
  NativeMacroSession &Sess = session();
  const ReflectionValue *TypeR = Sess.info(Type, "seq_append_value");
  if (!Sess.sequence(S, "seq_append_value") || !TypeR || !V)
    return 0;
  ReflectionValue Ty = *TypeR;
  NativeValue Val;
  if (!toNative(Sess, *V, Val, "seq_append_value"))
    return 0;
  NativeReflectionQueries *Queries = Sess.getQueries();
  Token Tok;
  std::string Error = "seq_append_value: no evaluation answers it here";
  if (!Queries || !Queries->makeValueToken(Ty, Val, Tok, Error)) {
    Sess.failMeta(Error);
    return 0;
  }
  Tok.setLocation(Sess.getCallLoc());
  Tok.setAnnotationEndLoc(Sess.getCallLoc());
  return append(Sess, S, Tok, "seq_append_value");
}

const tin_api TheAPI = {
    TIN_API_VERSION,
    sizeof(tin_api),
    seqSize,
    seqAt,
    tokenKind,
    tokenSpelling,
    tokenEntity,
    tokenValueText,
    identifierOf,
    displayStringOf,
    hasIdentifier,
    isType,
    isClassType,
    isNamespace,
    isFunction,
    isVariable,
    isNonstaticDataMember,
    isClassMember,
    typeOf,
    parentOf,
    dealias,
    membersOf,
    nonstaticDataMembersOf,
    seqNew,
    seqAppendText,
    seqAppendEntity,
    seqAppendSeq,
    seqAppendToken,
    lastError,
    invoke,
    arraySize,
    arrayAt,
    arrayNew,
    arrayAppend,
    errorAt,
    warningAt,
    noteAt,
    dependOnFile,
    invokeInfo,
    listNew,
    listAppend,
    listSize,
    listAt,
    tokenValue,
    seqAppendValue,
};

} // namespace

const tin_api *NativeMacroSession::api() { return &TheAPI; }
