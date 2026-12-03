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
#include "clang/AST/Type.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Lex/Lexer.h"
#include "clang/Lex/PPCallbacks.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/DiagnosticCheckpoint.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/MemoryBuffer.h"
#include <cstring>

// The C interface, as native libraries see it (a resource header; it is
// plain C and includes only <stdint.h>).
#include "../Headers/token_injection_native.h"

using namespace clang;

/// The buffer seq_append_text lexes into: its tokens have no place in the
/// source, so diagnostics at them go to the call.
static constexpr StringRef NativeTextBuffer = "<native macro text>";

//===----------------------------------------------------------------------===//
// Signatures and lexing
//===----------------------------------------------------------------------===//

/// \p DC without linkage specifications and inline namespaces around it.
static const DeclContext *enclosing(const DeclContext *DC) {
  while (true) {
    DC = DC->getRedeclContext();
    const auto *NS = dyn_cast<NamespaceDecl>(DC);
    if (!NS || !NS->isInline())
      return DC;
    DC = NS->getParent();
  }
}

static bool isNamespaceNamed(const DeclContext *DC, StringRef Name,
                        bool InGlobal) {
  const auto *NS = dyn_cast<NamespaceDecl>(enclosing(DC));
  return NS && NS->getIdentifier() && NS->getName() == Name &&
         (!InGlobal || enclosing(NS->getParent())->isTranslationUnit());
}

/// A class \p Name at namespace scope: global, or std::meta when \p StdMeta.
static bool isClassNamed(QualType T, StringRef Name, bool StdMeta) {
  const auto *RD = T->getAsRecordDecl();
  if (!RD || !RD->getIdentifier() || RD->getName() != Name)
    return false;
  const DeclContext *DC = enclosing(RD->getDeclContext());
  if (!StdMeta)
    return DC->isTranslationUnit();
  return isNamespaceNamed(DC, "meta", /*InGlobal=*/false) &&
         isNamespaceNamed(cast<NamespaceDecl>(DC)->getParent(), "std",
                     /*InGlobal=*/true);
}

static bool isU32(ASTContext &Ctx, QualType T) {
  return T->isUnsignedIntegerType() && !T->isBooleanType() &&
         !T->isEnumeralType() && Ctx.getTypeSize(T) == 32;
}

NativeInterface clang::getNativeInterface(const FunctionDecl *FD) {
  ASTContext &Ctx = FD->getASTContext();
  const auto *FPT = FD->getType()->getAs<FunctionProtoType>();
  if (!FPT || FPT->isVariadic())
    return NativeInterface::None;
  QualType Ret = FPT->getReturnType();
  if (!isClassNamed(Ret, "native_result", /*StdMeta=*/true) &&
      !isClassNamed(Ret, "tin_result", /*StdMeta=*/false))
    return NativeInterface::None;
  ArrayRef<QualType> P = FPT->getParamTypes();
  if (P.size() == 1 &&
      Ctx.hasSameType(P[0], Ctx.getPointerType(Ctx.CharTy.withConst())))
    return NativeInterface::Text;
  if (P.size() == 3 && P[0]->isPointerType() &&
      P[0]->getPointeeType().isConstQualified() &&
      isClassNamed(P[0]->getPointeeType(), "tin_api", /*StdMeta=*/false) &&
      isU32(Ctx, P[1]) && P[2]->isPointerType() &&
      !P[2]->getPointeeType().isConstQualified() &&
      isU32(Ctx, P[2]->getPointeeType()))
    return NativeInterface::Structured;
  return NativeInterface::None;
}

void clang::lexNativeText(Preprocessor &PP, StringRef Text, StringRef Name,
                          SmallVectorImpl<Token> &Out) {
  SourceManager &SM = PP.getSourceManager();
  FileID FID =
      SM.createFileID(llvm::MemoryBuffer::getMemBufferCopy(Text, Name));
  Lexer L(FID, SM.getBufferOrFake(FID), SM, PP.getLangOpts());
  Token Tok;
  while (true) {
    L.LexFromRawLexer(Tok);
    if (Tok.is(tok::eof))
      break;
    if (Tok.is(tok::raw_identifier))
      PP.LookUpIdentifierInfo(Tok);
    Out.push_back(Tok);
  }
}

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

static const char *kindName(NativeMacroSession::Kind K) {
  switch (K) {
  case NativeMacroSession::Kind::Sequence:
    return "a token sequence";
  case NativeMacroSession::Kind::Token:
    return "a token";
  case NativeMacroSession::Kind::Info:
    return "a reflection";
  }
  llvm_unreachable("unknown handle kind");
}

const TokenSequence **NativeMacroSession::sequence(uint32_t H,
                                                   const char *Fn) {
  if (H == 0 || H > Entries.size() || Entries[H - 1].K != Kind::Sequence) {
    failMisuse(Twine(Fn) + ": " + Twine(H) + " is not a handle of " +
               kindName(Kind::Sequence));
    return nullptr;
  }
  return &Entries[H - 1].Seq;
}

const Token *NativeMacroSession::token(uint32_t H, const char *Fn) {
  if (H == 0 || H > Entries.size() || Entries[H - 1].K != Kind::Token) {
    failMisuse(Twine(Fn) + ": " + Twine(H) + " is not a handle of " +
               kindName(Kind::Token));
    return nullptr;
  }
  return &Entries[H - 1].Tok;
}

bool NativeMacroSession::info(uint32_t H, const char *Fn) {
  // No reflection crosses the boundary yet (NAT-REFL): every handle given
  // as one is a misuse.
  return failMisuse(Twine(Fn) + ": " + Twine(H) + " is not a handle of " +
                    kindName(Kind::Info));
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
  SourceManager &SM = PP.getSourceManager();
  SourceLocation Loc = Tok->getLocation();
  if (Loc.isInvalid() ||
      SM.getBufferOrFake(SM.getFileID(SM.getSpellingLoc(Loc)))
              .getBufferIdentifier() == NativeTextBuffer)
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

bool NativeMacroSession::callStructured(void *Fn, const TokenSequence *Args,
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
    return false;
  }
  if (!R.ok) {
    Message = R.text ? R.text : "the native function failed";
    return false;
  }
  if (FirstError) {
    Message = *FirstError;
    return false;
  }
  const TokenSequence **P = sequence(ResultH, "result");
  if (!P) {
    Message = *Misuse;
    return false;
  }
  Result = *P;
  return true;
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

tin_info tokenEntity(tin_token T) {
  // No entity tokens yet (T1-VALUES): 0 for every token.
  session().token(T, "token_entity");
  return 0;
}

const char *tokenValueText(tin_token T) {
  session().token(T, "token_value_text");
  return nullptr;
}

// Reflection level (NAT-REFL): no reflection handle exists yet.
const char *infoString(tin_info R, const char *Fn) {
  session().info(R, Fn);
  return nullptr;
}
int32_t infoPred(tin_info R, const char *Fn) {
  session().info(R, Fn);
  return 0;
}
const char *identifierOf(tin_info R) { return infoString(R, "identifier_of"); }
const char *displayStringOf(tin_info R) {
  return infoString(R, "display_string_of");
}
int32_t hasIdentifier(tin_info R) { return infoPred(R, "has_identifier"); }
int32_t isType(tin_info R) { return infoPred(R, "is_type"); }
int32_t isClassType(tin_info R) { return infoPred(R, "is_class_type"); }
int32_t isNamespace(tin_info R) { return infoPred(R, "is_namespace"); }
int32_t isFunction(tin_info R) { return infoPred(R, "is_function"); }
int32_t isVariable(tin_info R) { return infoPred(R, "is_variable"); }
int32_t isNonstaticDataMember(tin_info R) {
  return infoPred(R, "is_nonstatic_data_member");
}
int32_t isClassMember(tin_info R) { return infoPred(R, "is_class_member"); }
tin_info typeOf(tin_info R) { return infoPred(R, "type_of"); }
tin_info parentOf(tin_info R) { return infoPred(R, "parent_of"); }
tin_info dealias(tin_info R) { return infoPred(R, "dealias"); }
uint32_t membersOf(tin_info R, tin_info *, uint32_t) {
  session().info(R, "members_of");
  return UINT32_MAX;
}
uint32_t nonstaticDataMembersOf(tin_info R, tin_info *, uint32_t) {
  session().info(R, "nonstatic_data_members_of");
  return UINT32_MAX;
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
  if (!Text) {
    Sess.failMisuse("seq_append_text: the text is a null pointer");
    return 0;
  }
  SmallVector<Token, 16> Toks;
  lexNativeText(Sess.getPreprocessor(), Text, NativeTextBuffer, Toks);
  return append(Sess, S, Toks, "seq_append_text");
}

int32_t seqAppendEntity(tin_seq S, tin_info R) {
  NativeMacroSession &Sess = session();
  if (!Sess.sequence(S, "seq_append_entity"))
    return 0;
  Sess.info(R, "seq_append_entity");
  return 0;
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
