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
  Entries.push_back({Kind::Info, nullptr, Token(), R});
  return Entries.size();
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

// Version 2 and 3 members of later tickets (NAT-INVOKE, NAT-WIRE).
int32_t invoke(const char *, const tin_value *, uint32_t, tin_value *) {
  return notYet("invoke");
}
uint32_t arraySize(tin_array) { return notYet("array_size"); }
tin_info arrayAt(tin_array, uint32_t) { return notYet("array_at"); }
tin_array arrayNew() { return notYet("array_new"); }
int32_t arrayAppend(tin_array, tin_info) { return notYet("array_append"); }
int32_t invokeInfo(tin_info, const tin_value *, uint32_t, tin_value *) {
  return notYet("invoke_info");
}
tin_list listNew() { return notYet("list_new"); }
int32_t listAppend(tin_list, const tin_value *) { return notYet("list_append"); }
uint32_t listSize(tin_list) { return notYet("list_size"); }
int32_t listAt(tin_list, uint32_t, tin_value *) { return notYet("list_at"); }
int32_t tokenValue(tin_token, tin_value *) { return notYet("token_value"); }
int32_t seqAppendValue(tin_seq, tin_info, const tin_value *) {
  return notYet("seq_append_value");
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
