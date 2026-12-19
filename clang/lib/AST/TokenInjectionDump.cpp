//===--- TokenInjectionDump.cpp - Dumps of what metaprogramming did -------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The writer of -fdump-lang-injection and -fdump-lang-class-final
// (clang/AST/TokenInjectionDump.h).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/TokenInjectionDump.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclFriend.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/DiagnosticFrontend.h"
#include "clang/Basic/SourceManager.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/raw_ostream.h"

using namespace clang;

TokenInjectionDump::TokenInjectionDump(ASTContext &C,
                                       std::unique_ptr<raw_ostream> Owned,
                                       raw_ostream *OS)
    : Ctx(C), Owned(std::move(Owned)), OS(OS) {}

TokenInjectionDump::~TokenInjectionDump() { OS->flush(); }

//===----------------------------------------------------------------------===//
// The final class definitions
//===----------------------------------------------------------------------===//
//
// -fdump-lang-class-final: for every
// class that metaprogramming touched, when it is complete, the definition as
// text: the head (template<> for a specialization, the annotations, the
// final base clause, a comment per base added), the members in their final
// order with access labels where the access changes; a member as written
// (the tokens of its member-declaration), one added with "// added by <who>
// at <file>:<line>" and its content tag, a replaced body or initializer in
// its new form; a member without tokens (an instantiated one) as the
// declaration printer writes it.

struct TokenInjectionDump::MemberRecord {
  SmallVector<const Decl *, 1> Decls;
  SmallVector<Token, 0> Toks;
  bool Added = false;
  Origin By;
  std::string Tag;
};

struct TokenInjectionDump::ClassRecord {
  SmallVector<std::unique_ptr<MemberRecord>, 0> Members;
  /// The record of each declaration (key()).
  llvm::DenseMap<const Decl *, unsigned> ByDecl;
};

const Decl *TokenInjectionDump::key(const Decl *D) {
  if (const auto *TD = dyn_cast<TemplateDecl>(D))
    if (const Decl *T = TD->getTemplatedDecl())
      D = T;
  return D->getCanonicalDecl();
}

const TokenInjectionDump::DeclEdits *
TokenInjectionDump::editsOf(const Decl *D) const {
  auto It = Edits.find(key(D));
  return It == Edits.end() ? nullptr : It->second.get();
}

TokenInjectionDump::DeclEdits &TokenInjectionDump::edits(const Decl *D) {
  std::unique_ptr<DeclEdits> &E = Edits[key(D)];
  if (!E)
    E = std::make_unique<DeclEdits>();
  return *E;
}

std::string TokenInjectionDump::where(SourceLocation Loc) const {
  const SourceManager &SM = Ctx.getSourceManager();
  PresumedLoc PL = SM.getPresumedLoc(SM.getFileLoc(Loc));
  if (PL.isInvalid())
    return "<unknown>";
  return (Twine(PL.getFilename()) + ":" + Twine(PL.getLine())).str();
}

std::string TokenInjectionDump::calleeName(const Expr *Callable) {
  if (!Callable)
    return "<injection>";
  const Expr *E = Callable->IgnoreParenImpCasts();
  if (const auto *CE = dyn_cast<CallExpr>(E))
    if (const FunctionDecl *FD = CE->getDirectCallee())
      return metafunctionName(FD);
  if (const auto *DRE = dyn_cast<DeclRefExpr>(E)) {
    if (const auto *FD = dyn_cast<FunctionDecl>(DRE->getDecl()))
      return metafunctionName(FD);
    return DRE->getDecl()->getQualifiedNameAsString();
  }
  if (const auto *OE = dyn_cast<OverloadExpr>(E))
    return OE->getName().getAsString();
  return "<decorator>";
}

void TokenInjectionDump::noteInjectionBy(SourceLocation Site, StringRef Who,
                                         const Decl *Decorated,
                                         StringRef Macro) {
  InjectionsBy[Site] = {Who.str(), Decorated, Macro.str()};
}

TokenInjectionDump::OriginScope::OriginScope(TokenInjectionDump *Dump,
                                             const Decl *Decorated,
                                             const Expr *Callable,
                                             SourceLocation Loc)
    : Dump(Dump) {
  if (Dump) {
    Origin O{calleeName(Callable), Loc, Origin::Decorated, "", {}};
    O.Decorator = O.Who;
    Dump->Scopes.push_back({std::move(O), Decorated});
  }
}

TokenInjectionDump::OriginScope::~OriginScope() {
  if (Dump)
    Dump->Scopes.pop_back();
}

TokenInjectionDump::Origin TokenInjectionDump::originOf(SourceLocation Site,
                                                        FileID FID,
                                                        bool MacroCall) const {
  SourceLocation Located = Site;
  if (auto C = ExpansionCalls.find(FID); C != ExpansionCalls.end())
    Site = C->second;
  auto It = InjectionsBy.find(Site);
  bool Known = It != InjectionsBy.end();
  if (MacroCall)
    return {Known ? It->second.Who : "<injection>",
            Site,
            Origin::Macro,
            Known ? It->second.Macro : "",
            {}};
  // The operations of a running decorator or hook, what it queued with
  // queue_injection included (by the caller of queue_injection), are parsed
  // at the decorator. A consteval block evaluated meanwhile has its own sites.
  if (!Scopes.empty() &&
      (!Known || It->second.Decorated == Scopes.back().Decorated))
    return {Known ? It->second.Who : Scopes.back().O.Who,
            Scopes.back().O.Where,
            Origin::Decorated,
            Scopes.back().O.Decorator,
            {}};
  return {Known ? It->second.Who : "<injection>", Site, Origin::Injected, "",
          Located};
}

void TokenInjectionDump::noteMember(const CXXRecordDecl *Class,
                                    ArrayRef<Decl *> Decls,
                                    ArrayRef<Token> Toks, const Origin *Added,
                                    StringRef Tag) {
  std::unique_ptr<ClassRecord> &CR = Classes[Class];
  if (!CR)
    CR = std::make_unique<ClassRecord>();
  auto R = std::make_unique<MemberRecord>();
  R->Toks.assign(Toks.begin(), Toks.end());
  if (Added) {
    R->Added = true;
    R->By = *Added;
  }
  R->Tag = Tag.str();
  unsigned Index = CR->Members.size();
  for (Decl *D : Decls) {
    if (!D)
      continue;
    R->Decls.push_back(D);
    CR->ByDecl[key(D)] = Index;
    if (Added)
      AddedBy[key(D)] = *Added;
    // struct N { ... } n; defines N too.
    if (isa<FieldDecl, VarDecl>(D))
      if (const TagDecl *TD = cast<ValueDecl>(D)->getType()->getAsTagDecl();
          TD && TD->isEmbeddedInDeclarator() &&
          TD->getLexicalDeclContext() == Class)
        CR->ByDecl.try_emplace(key(TD), Index);
  }
  CR->Members.push_back(std::move(R));
}

void TokenInjectionDump::noteReplaced(const Decl *D, bool Body,
                                      const TokenSequence *Toks, StringRef Who,
                                      SourceLocation Where) {
  DeclEdits &E = edits(D);
  E.Replaced = Body ? 1 : 2;
  E.Toks = Toks;
  E.ByWho = Who.str();
  E.ByWhere = Where;
  E.Note = (Twine(Body ? "body" : "initializer") + " set by " + Who + " at " +
            where(Where))
               .str();
}

void TokenInjectionDump::noteBaseAdded(const CXXRecordDecl *Class,
                                       const QualType &Base, StringRef Who,
                                       SourceLocation Where) {
  DeclEdits &E = edits(Class);
  PrintingPolicy Policy = Ctx.getPrintingPolicy();
  Policy.SuppressTagKeyword = true;
  if (!E.BaseNotes.empty())
    E.BaseNotes += "; ";
  E.BaseNotes += "base " + Base.getAsString(Policy) + " added by " + Who.str() +
                 " at " + where(Where);
}

void TokenInjectionDump::noteAnnotationsChanged(const Decl *D) {
  edits(D).Annotated = true;
}

/// The annotations of \p D as [[=v]] each: after \p Sep, or followed by a
/// space if \p Sep is empty.
std::string TokenInjectionDump::annotationText(const ASTContext &C,
                                               const CXX26AnnotationAttr *A) {
  PrintingPolicy Policy = C.getPrintingPolicy();
  Policy.SuppressTagKeyword = true;
  Policy.Bool = true;
  Policy.FullyQualifiedName = true;
  Policy.UseEnumeratorsInValues = true;
  std::string Text;
  llvm::raw_string_ostream Out(Text);
  Out << "[[=";
  if (A->getArg()->isValueDependent())
    A->getArg()->printPretty(Out, nullptr, Policy);
  else
    A->getValue().printPretty(Out, Policy, A->getArg()->getType(), &C);
  Out << "]]";
  return Text;
}

static void printAnnotations(raw_ostream &Out, const ASTContext &C,
                             const Decl *D, StringRef Sep) {
  if (const auto *TD = dyn_cast<TemplateDecl>(D))
    D = TD->getTemplatedDecl();
  for (const auto *A : D->specific_attrs<CXX26AnnotationAttr>()) {
    if (A->isRemoved())
      continue;
    Out << Sep << TokenInjectionDump::annotationText(C, A);
    if (Sep.empty())
      Out << ' ';
  }
}

/// Removes the annotations ('[[' '=' ... ']]') from \p Toks.
static void stripAnnotations(SmallVectorImpl<Token> &Toks) {
  for (unsigned I = 0; I + 2 < Toks.size();) {
    if (!Toks[I].is(tok::l_square) || !Toks[I + 1].is(tok::l_square) ||
        !Toks[I + 2].is(tok::equal)) {
      ++I;
      continue;
    }
    unsigned Depth = 0, J = I;
    for (; J != Toks.size(); ++J) {
      if (Toks[J].is(tok::l_square))
        ++Depth;
      else if (Toks[J].is(tok::r_square) && --Depth == 0)
        break;
    }
    if (J == Toks.size())
      return;
    Toks.erase(Toks.begin() + I, Toks.begin() + J + 1);
  }
}

/// Where the written body (\p Body) or initializer of a declaration begins
/// in its tokens \p Toks: the first '{', '=', 'try' or ':' (an initializer:
/// '=' or '{') outside brackets; otherwise at its final ';'.
static unsigned replacedStart(ArrayRef<Token> Toks, bool Body) {
  int Depth = 0;
  for (unsigned I = 0, N = Toks.size(); I != N; ++I) {
    const Token &T = Toks[I];
    if (Depth == 0 && (T.isOneOf(tok::l_brace, tok::equal) ||
                       (Body && T.isOneOf(tok::kw_try, tok::colon))))
      return I;
    if (T.isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
      ++Depth;
    else if (T.isOneOf(tok::r_paren, tok::r_square, tok::r_brace))
      --Depth;
  }
  if (!Toks.empty() && Toks.back().is(tok::semi))
    return Toks.size() - 1;
  return Toks.size();
}

static constexpr unsigned MemberPrintFlags =
    TokenSequence::PrintLines | TokenSequence::PrintMarks;

/// A member from its written tokens \p Toks: without annotations if
/// \p Annotated, and with the body (\p Replaced 1) or initializer (2) set to
/// \p New if \p Replaced is not zero.
static void printMemberTokens(raw_ostream &Out, ASTContext &Ctx,
                              SmallVector<Token, 32> Toks, bool Annotated,
                              unsigned Replaced, const TokenSequence *New) {
  if (Annotated)
    stripAnnotations(Toks);
  if (Replaced) {
    Toks.resize(replacedStart(Toks, Replaced == 1));
    Toks.append(New->tokens().begin(), New->tokens().end());
    if (Replaced == 2) {
      Token Semi;
      Semi.startToken();
      Semi.setKind(tok::semi);
      Toks.push_back(Semi);
    }
  }
  TokenSequence::create(Ctx, Toks)->print(Out, Ctx, MemberPrintFlags);
}

/// A member without tokens: the declaration printer's declaration, then the
/// new body (\p Replaced 1) or initializer (2) \p New.
static void printMemberDeclaration(raw_ostream &Out, ASTContext &Ctx,
                                   const Decl *D, unsigned Replaced,
                                   const TokenSequence *New) {
  PrintingPolicy Policy = Ctx.getPrintingPolicy();
  Policy.TerseOutput = true;
  D->print(Out, Policy);
  if (!Replaced) {
    Out << ';';
    return;
  }
  Out << ' ';
  New->print(Out, Ctx, MemberPrintFlags);
  if (Replaced == 2)
    Out << ';';
}

/// The lines of \p Text indented, with the comment \p Notes after the last.
static void printIndentedWithNotes(raw_ostream &Out, StringRef Text,
                                   StringRef Notes) {
  SmallVector<StringRef, 8> Lines;
  Text.rtrim('\n').split(Lines, '\n');
  for (unsigned I = 0, N = Lines.size(); I != N; ++I) {
    Out << "  " << Lines[I];
    if (I + 1 == N && !Notes.empty())
      Out << "  // " << Notes;
    Out << '\n';
  }
}

void TokenInjectionDump::printMember(raw_ostream &Out, const MemberRecord *R,
                                     const Decl *D) {
  const DeclEdits *E = nullptr;
  if (R) {
    for (const Decl *M : R->Decls)
      if ((E = editsOf(M)))
        break;
  } else {
    E = editsOf(D);
  }
  bool Annotated = E && E->Annotated;
  unsigned Replaced = E ? E->Replaced : 0;
  const TokenSequence *New = E ? E->Toks : nullptr;
  std::string Text;
  llvm::raw_string_ostream TOS(Text);
  if (R && !R->Toks.empty()) {
    printMemberTokens(TOS, Ctx,
                      SmallVector<Token, 32>(R->Toks.begin(), R->Toks.end()),
                      Annotated, Replaced, New);
  } else {
    printMemberDeclaration(TOS, Ctx, D, Replaced, New);
    Annotated = true;
  }
  if (Annotated) {
    std::string Prefix;
    llvm::raw_string_ostream POS(Prefix);
    printAnnotations(POS, Ctx, D, /*Sep=*/"");
    Text = Prefix + Text;
  }
  // The comments, after the last line.
  std::string Notes = E ? E->Note : "";
  if (R && R->Added)
    Notes = "added by " + R->By.Who + " at " + where(R->By.Where) +
            (Notes.empty() ? "" : "; " + Notes);
  if (R && !R->Tag.empty())
    Notes += (Notes.empty() ? "" : "; ") + ("tag " + R->Tag);
  printIndentedWithNotes(Out, Text, Notes);
}

static StringRef accessSpelling(AccessSpecifier AS) {
  switch (AS) {
  case AS_public:
    return "public";
  case AS_protected:
    return "protected";
  case AS_private:
    return "private";
  case AS_none:
    break;
  }
  return "";
}

/// The head of the definition of \p Class, up to its '{', and the comment
/// \p BaseNotes after it.
static void printClassHead(raw_ostream &Out, ASTContext &Ctx,
                           const CXXRecordDecl *Class, StringRef BaseNotes) {
  PrintingPolicy Policy = Ctx.getPrintingPolicy();
  Policy.SuppressTagKeyword = true;
  const TemplateParameterList *Params = nullptr;
  if (const auto *P = dyn_cast<ClassTemplatePartialSpecializationDecl>(Class))
    Params = P->getTemplateParameters();
  else if (isa<ClassTemplateSpecializationDecl>(Class))
    Out << "template<> ";
  else if (const ClassTemplateDecl *CT = Class->getDescribedClassTemplate())
    Params = CT->getTemplateParameters();
  if (Params) {
    Out << "template<";
    for (unsigned I = 0, N = Params->size(); I != N; ++I) {
      if (I)
        Out << ", ";
      Params->getParam(I)->print(Out, Policy);
    }
    Out << "> ";
  }
  Out << Class->getKindName();
  printAnnotations(Out, Ctx, Class, /*Sep=*/" ");
  Out << ' ';
  if (const auto *CTS = dyn_cast<ClassTemplateSpecializationDecl>(Class))
    CTS->getNameForDiagnostic(Out, Policy, /*Qualified=*/true);
  else
    Class->printQualifiedName(Out, Policy);
  if (Class->hasAttr<FinalAttr>())
    Out << " final";
  bool First = true;
  for (const CXXBaseSpecifier &B : Class->bases()) {
    Out << (First ? " : " : ", ") << accessSpelling(B.getAccessSpecifier())
        << ' ' << (B.isVirtual() ? "virtual " : "");
    B.getType().print(Out, Policy);
    if (B.isPackExpansion())
      Out << "...";
    First = false;
  }
  Out << " {";
  if (!BaseNotes.empty())
    Out << "  // " << BaseNotes;
  Out << '\n';
}

void TokenInjectionDump::printClass(const CXXRecordDecl *Class) {
  std::unique_ptr<ClassRecord> CR;
  if (auto It = Classes.find(Class); It != Classes.end()) {
    CR = std::move(It->second);
    Classes.erase(It);
  }
  // Touched: members added, the class or a member edited.
  const DeclEdits *CE = editsOf(Class);
  bool Touched = CE != nullptr;
  if (CR)
    for (const auto &R : CR->Members)
      Touched |= R->Added;
  for (const Decl *D : Class->decls())
    Touched |= editsOf(D) != nullptr;
  if (!Touched)
    return;
  if (ChangedSet.insert(Class).second)
    Changed.push_back(Class);
  if (!Writes)
    return;

  raw_ostream &Out = *OS;
  printClassHead(Out, Ctx, Class, CE ? StringRef(CE->BaseNotes) : "");

  // The members in their final order. Friends, static_assert and consteval
  // blocks are not members; compiler-generated members are not shown.
  AccessSpecifier Cur = Class->isClass() ? AS_private : AS_public;
  llvm::SmallPtrSet<const MemberRecord *, 16> Printed;
  for (const Decl *D : Class->decls()) {
    if (D->isImplicit() ||
        isa<AccessSpecDecl, FriendDecl, StaticAssertDecl, ConstevalBlockDecl,
            EmptyDecl, IndirectFieldDecl>(D))
      continue;
    const MemberRecord *R = nullptr;
    if (CR)
      if (auto It = CR->ByDecl.find(key(D)); It != CR->ByDecl.end())
        R = CR->Members[It->second].get();
    if (R && !Printed.insert(R).second)
      continue;
    AccessSpecifier AS = D->getAccess();
    if (AS != AS_none && AS != Cur) {
      Out << accessSpelling(AS) << ":\n";
      Cur = AS;
    }
    printMember(Out, R, D);
  }
  Out << "};\n\n";
  // The front end may end without destroying Sema (-disable-free).
  Out.flush();
}

std::unique_ptr<TokenInjectionDump>
TokenInjectionDump::createRecorder(ASTContext &C) {
  auto Null = std::make_unique<llvm::raw_null_ostream>();
  raw_ostream *OS = Null.get();
  std::unique_ptr<TokenInjectionDump> D(
      new TokenInjectionDump(C, std::move(Null), OS));
  D->Writes = false;
  return D;
}

std::unique_ptr<TokenInjectionDump>
TokenInjectionDump::create(ASTContext &C, StringRef Path, StringRef Name) {
  std::unique_ptr<raw_ostream> Owned;
  raw_ostream *OS;
  if (Path == "stdout" || Path == "-") {
    OS = &llvm::outs();
  } else if (Path == "stderr") {
    OS = &llvm::errs();
  } else {
    std::error_code EC;
    auto File = std::make_unique<llvm::raw_fd_ostream>(Path, EC,
                                                       llvm::sys::fs::OF_Text);
    if (EC) {
      C.getDiagnostics().Report(diag::err_fe_unable_to_open_output)
          << Path << EC.message();
      return nullptr;
    }
    OS = File.get();
    Owned = std::move(File);
  }
  *OS << ";; -fdump-lang-" << Name << ", format 1\n";
  return std::unique_ptr<TokenInjectionDump>(
      new TokenInjectionDump(C, std::move(Owned), OS));
}

unsigned TokenInjectionDump::levelOf(SourceLocation Loc) const {
  // As the depth limit of macro calls (ParseMacroCall.cpp): the expansions
  // of token injection the location is in, macro arguments looked through.
  const SourceManager &SM = Ctx.getSourceManager();
  unsigned Level = 0;
  for (; Loc.isMacroID(); Loc = SM.getImmediateMacroCallerLoc(Loc)) {
    if (SM.isMacroArgExpansion(Loc))
      continue;
    if (SM.getSLocEntry(SM.getFileID(Loc)).getExpansion().getKind() !=
        SrcMgr::ExpansionKind::Macro)
      ++Level;
  }
  if (!Evaluations.empty())
    Level = std::max(Level, Evaluations.back());
  return Level;
}

void TokenInjectionDump::writeHeader(unsigned Level, StringRef Kind,
                                     StringRef Name, StringRef Target,
                                     SourceLocation Loc, StringRef Extra) {
  raw_ostream &Out = *OS;
  Out << std::string(2 * Level, ' ') << '#' << ++Records << ' ' << Kind << ' '
      << Name;
  if (!Target.empty())
    Out << " -> " << Target;
  // Where the trigger was written (also inside injected tokens).
  const SourceManager &SM = Ctx.getSourceManager();
  PresumedLoc PL = SM.getPresumedLoc(SM.getSpellingLoc(Loc));
  Out << " at ";
  if (PL.isValid())
    Out << PL.getFilename() << ':' << PL.getLine() << ':' << PL.getColumn();
  else
    Out << "<unknown>";
  if (!Extra.empty())
    Out << ' ' << Extra;
  Out << '\n';
  // The front end may end without destroying Sema (-disable-free).
  Out.flush();
}

void TokenInjectionDump::writeLines(unsigned Level, StringRef Text) {
  std::string Indent(2 * Level, ' ');
  StringRef Rest = Text.rtrim('\n');
  while (!Rest.empty()) {
    auto [Line, Tail] = Rest.split('\n');
    *OS << Indent << "  | " << Line << '\n';
    Rest = Tail;
  }
  OS->flush();
}

void TokenInjectionDump::record(unsigned Level, StringRef Kind, StringRef Name,
                                StringRef Target, SourceLocation Loc,
                                StringRef Extra, const TokenSequence *Toks) {
  writeHeader(Level, Kind, Name, Target, Loc, Extra);
  if (!Toks || Toks->empty())
    return;
  std::string Text;
  llvm::raw_string_ostream TOS(Text);
  Toks->print(TOS, Ctx, TokenSequence::PrintLines | TokenSequence::PrintMarks);
  writeLines(Level, Text);
}

void TokenInjectionDump::recordText(unsigned Level, StringRef Kind,
                                    StringRef Name, StringRef Target,
                                    SourceLocation Loc, StringRef Extra,
                                    StringRef Text) {
  writeHeader(Level, Kind, Name, Target, Loc, Extra);
  writeLines(Level, Text);
}

std::string TokenInjectionDump::metafunctionName(const FunctionDecl *Caller) {
  // A consteval block is evaluated as the call of a lambda ([dcl.pre]).
  const auto *MD = dyn_cast_or_null<CXXMethodDecl>(Caller);
  if (!Caller || (MD && MD->getParent()->isLambdaForConstevalBlock()))
    return "<consteval-block>";
  return Caller->getQualifiedNameAsString();
}

std::string TokenInjectionDump::entityName(const Decl *D) {
  if (!D)
    return "";
  if (isa<TranslationUnitDecl>(D))
    return "::";
  if (const auto *ND = dyn_cast<NamedDecl>(D)) {
    // A specialization with its arguments: W<int>.
    if (isa<ClassTemplateSpecializationDecl, VarTemplateSpecializationDecl>(
            ND) ||
        (isa<FunctionDecl>(ND) &&
         cast<FunctionDecl>(ND)->getTemplateSpecializationArgs())) {
      std::string Name;
      llvm::raw_string_ostream OS(Name);
      ND->getNameForDiagnostic(OS, ND->getASTContext().getPrintingPolicy(),
                               /*Qualified=*/true);
      return Name;
    }
    return ND->getQualifiedNameAsString();
  }
  return "";
}
