//===--- SemaAddedMembers.cpp - Symbol names of added members -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The content tags of added members: a member that metaprogramming adds to a
// class keeps its external linkage, but its name carries the ABI tag "inj"
// followed by 16 hex digits of the FNV-1a 64 hash of the canonical spellings
// of the tokens of the added member-declaration, joined by single spaces.
// Two translation units may add different members of one name; equal ones
// merge. The parser finds the added member-declarations and their tokens
// (ParseAddedMembers.cpp).
//
// What is added to a class of a named module belongs to the module, without
// the tag, when a unit of the module adds it, or while a specialization of
// the module's template is being defined (what the template's own blocks,
// decorators and hooks declare at an instantiation, wherever it happens; its
// definitions are inline, as the instantiated members are). Added anywhere
// else, it belongs to the translation unit that added it: it carries the tag,
// and its definitions are inline, since in a named module a member defined in
// its class is not inline by itself.
//
// A discarded or replaced entity carries the tag "dis" with the same hash of
// its own declaration: another entity may take its name, and the two have
// different symbol names.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclFriend.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Mangle.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Lex/LiteralSupport.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/raw_ostream.h"

using namespace clang;

/// Whether the members added to \p RD carry the content tag: a named class with
/// external linkage, unless the members belong to its named module (added in
/// a unit of it). A local class, a class in an unnamed namespace or inside an
/// unnamed class is left alone before its linkage is computed (an unnamed class
/// may get a name for linkage purposes later).
static bool isTaggedClass(SemaTokenInjection &STI, const CXXRecordDecl *RD) {
  for (const DeclContext *DC = RD; DC; DC = DC->getParent()) {
    if (DC->isFunctionOrMethod())
      return false;
    if (const auto *R = dyn_cast<RecordDecl>(DC); R && !R->getIdentifier())
      return false;
    if (const auto *NS = dyn_cast<NamespaceDecl>(DC);
        NS && NS->isAnonymousNamespace())
      return false;
  }
  if (!RD->isExternallyVisible())
    return false;
  if (RD->isInNamedModule() &&
      STI.getASTContext().isInSameModule(RD->getOwningModule(),
                                         STI.SemaRef.getCurrentModule()))
    return false;
  return true;
}

/// Makes the definitions \p D gives inline: functions, also those of a nested
/// class and friends defined in it.
static void makeDefinitionsInline(Decl *D) {
  if (auto *FTD = dyn_cast<FunctionTemplateDecl>(D))
    D = FTD->getTemplatedDecl();
  if (auto *Friend = dyn_cast<FriendDecl>(D))
    D = Friend->getFriendDecl();
  if (auto *FD = dyn_cast_or_null<FunctionDecl>(D)) {
    if (FD->isThisDeclarationADefinition() && !FD->isInlined())
      FD->setImplicitlyInline();
    return;
  }
  if (auto *RD = dyn_cast_or_null<CXXRecordDecl>(D))
    for (Decl *Member : RD->decls())
      makeDefinitionsInline(Member);
}

/// The declaration made by \p D that carries the content tag, if any:
/// non-virtual member functions other than
/// constructors, destructors and copy and move assignment operators (member
/// function templates by their templated declaration, which their
/// specializations copy), static data members, nested classes and
/// enumerations, hidden friends defined here. A declaration that redeclares
/// one made before keeps that one's name.
static NamedDecl *getTagTarget(Decl *D) {
  if (auto *FD = dyn_cast<FriendDecl>(D)) {
    NamedDecl *ND = FD->getFriendDecl();
    FunctionDecl *F = ND ? ND->getAsFunction() : nullptr;
    if (!F || F->getPreviousDecl() || !F->isThisDeclarationADefinition())
      return nullptr;
    return F;
  }
  if (auto *FTD = dyn_cast<FunctionTemplateDecl>(D))
    D = FTD->getTemplatedDecl();
  else if (auto *VTD = dyn_cast<VarTemplateDecl>(D))
    D = VTD->getTemplatedDecl();
  // A friend function defined in its friend declaration.
  if (auto *F = dyn_cast<FunctionDecl>(D);
      F && !isa<CXXMethodDecl>(F) && F->getFriendObjectKind() != Decl::FOK_None)
    return F->getPreviousDecl() || !F->isThisDeclarationADefinition() ? nullptr
                                                                        : F;
  if (auto *MD = dyn_cast<CXXMethodDecl>(D)) {
    // An overrider that does not say 'virtual' is virtual already.
    if (isa<CXXConstructorDecl, CXXDestructorDecl>(MD) || MD->isVirtual() ||
        MD->isCopyAssignmentOperator() || MD->isMoveAssignmentOperator() ||
        MD->getPreviousDecl())
      return nullptr;
    return MD;
  }
  if (auto *VD = dyn_cast<VarDecl>(D))
    return VD->isStaticDataMember() && !VD->getPreviousDecl() ? VD : nullptr;
  if (auto *TD = dyn_cast<TagDecl>(D))
    return TD->isThisDeclarationADefinition() && !TD->getPreviousDecl()
               ? TD
               : nullptr;
  return nullptr;
}

/// Adds \p Tag to the ABI tags of \p D (sorted, as the ABI wants, next to a
/// written [[gnu::abi_tag]]).
static void addAbiTag(ASTContext &C, NamedDecl *D, StringRef Tag) {
  SmallVector<StringRef, 4> Tags;
  const auto *Old = D->getAttr<AbiTagAttr>();
  if (Old)
    llvm::append_range(Tags, Old->tags());
  if (llvm::is_contained(Tags, Tag))
    return;
  Tags.push_back(C.backupStr(Tag));
  llvm::sort(Tags);
  AbiTagAttr *New =
      Old ? AbiTagAttr::Create(C, Tags.data(), Tags.size(), *Old)
          : AbiTagAttr::CreateImplicit(C, Tags.data(), Tags.size(),
                                       D->getLocation());
  D->dropAttr<AbiTagAttr>();
  D->addAttr(New);
}

std::string SemaTokenInjection::onAddedMemberDeclaration(
    CXXRecordDecl *Class, ArrayRef<Decl *> Decls, ArrayRef<Token> Toks) {
  ASTContext &C = getASTContext();
  // Added by the code of another module's template while a specialization of
  // it is defined here: part of the instantiation.
  if (Class->isBeingDefined() && instantiationModule(Class)) {
    for (Decl *D : Decls)
      if (D)
        makeDefinitionsInline(D);
    return "";
  }
  if (Toks.empty() || !isTaggedClass(*this, Class))
    return "";
  SmallVector<NamedDecl *, 4> Targets;
  // The class or enumeration this member-declaration defines, if any.
  TagDecl *Defined = nullptr;
  for (Decl *D : Decls) {
    if (!D)
      continue;
    // 'struct N { ... } n;' declares n and defines N.
    if (isa<FieldDecl, VarDecl>(D))
      if (TagDecl *TD = cast<ValueDecl>(D)->getType()->getAsTagDecl();
          TD && TD->isEmbeddedInDeclarator() &&
          TD->getLexicalDeclContext() == Class) {
        Defined = TD;
        if (NamedDecl *T = getTagTarget(TD))
          Targets.push_back(T);
      }
    if (auto *TD = dyn_cast<TagDecl>(D); TD && TD->isThisDeclarationADefinition())
      Defined = TD;
    if (NamedDecl *T = getTagTarget(D))
      Targets.push_back(T);
  }
  if (Targets.empty())
    return "";

  // The tokens hashed: a nested class or enumeration up to the closing '}'
  // of its body (its tag is needed before the class is complete); otherwise
  // all of them, but a ';' that directly follows a closing '}'.
  ArrayRef<Token> Hashed = Toks;
  if (Defined) {
    SourceLocation End = Defined->getBraceRange().getEnd();
    for (unsigned I = 0, N = Hashed.size(); I != N; ++I)
      if (Hashed[I].getLocation() == End) {
        Hashed = Hashed.take_front(I + 1);
        break;
      }
  }
  if (Hashed.size() >= 2 && Hashed.back().is(tok::semi) &&
      Hashed[Hashed.size() - 2].is(tok::r_brace))
    Hashed = Hashed.drop_back();

  std::string Tag = computeAddedMemberTag(Hashed);
  for (NamedDecl *T : Targets) {
    addAbiTag(C, T, Tag);
    if (T->isInNamedModule())
      makeDefinitionsInline(T);
  }
  return Tag;
}

/// Appends '#' and the <template-arg> of the constant \p V of type \p T
/// (Itanium; floating values as the bits of the target format).
static void appendConstant(ItaniumMangleContext &MC, std::string &Out,
                           QualType T, const APValue &V) {
  llvm::raw_string_ostream OS(Out);
  OS << '#';
  MC.mangleTemplateArgValue(T, V, OS);
}

/// Appends a token bound to \p CE: for an entity token, '^^' and the Itanium
/// <reflection> of the entity (the operand of 'L' 'Dm' ... 'E'); for a value
/// token, its <template-arg>.
static void appendBoundToken(ItaniumMangleContext &MC, std::string &Out,
                             const ConstantExpr *CE, bool IsEntity) {
  if (!IsEntity) {
    appendConstant(MC, Out, CE->getType(), CE->getAPValueResult());
    return;
  }
  std::string M;
  llvm::raw_string_ostream OS(M);
  MC.mangleTemplateArgValue(CE->getType(), CE->getAPValueResult(), OS);
  StringRef R(M);
  R.consume_front("LDm");
  R.consume_back("E");
  Out += "^^";
  Out += R;
}

/// Appends the character literal \p Tok, spelled \p Spelling: '#' and the
/// <expr-primary> of the character, then the ud-suffix. False, appending
/// nothing, if the literal is not valid (it was diagnosed when it was lexed).
static bool appendCharLiteral(ASTContext &C, Preprocessor &PP,
                              ItaniumMangleContext &MC, std::string &Out,
                              const Token &Tok, StringRef Spelling) {
  DiagnosticsEngine &Diags = C.getDiagnostics();
  bool Suppressed = Diags.getSuppressAllDiagnostics();
  Diags.setSuppressAllDiagnostics(true);
  CharLiteralParser L(Spelling.begin(), Spelling.end(), Tok.getLocation(), PP,
                      Tok.getKind());
  Diags.setSuppressAllDiagnostics(Suppressed);
  if (L.hadError())
    return false;
  QualType T = L.isWide()    ? C.WideCharTy
               : L.isUTF8()  ? (C.getLangOpts().Char8 ? C.Char8Ty : C.CharTy)
               : L.isUTF16() ? C.Char16Ty
               : L.isUTF32() ? C.Char32Ty
               : L.isMultiChar() ? C.IntTy
                                 : C.CharTy;
  llvm::APSInt V(llvm::APInt(C.getIntWidth(T), L.getValue(),
                             /*isSigned=*/true),
                 T->isUnsignedIntegerType());
  appendConstant(MC, Out, T, APValue(V));
  Out += L.getUDSuffix();
  return true;
}

/// Appends the canonical spelling of the token \p Tok, which is not bound to
/// a value or entity.
static void appendTokenSpelling(ASTContext &C, Preprocessor &PP,
                                ItaniumMangleContext &MC, std::string &Out,
                                const Token &Tok) {
  if (Tok.isAnnotation()) {
    // An element: as printed (not compiler-independent).
    llvm::raw_string_ostream OS(Out);
    TokenSequence::create(C, Tok)->print(OS, C);
    return;
  }
  bool Invalid = false;
  SmallString<64> Buf;
  StringRef Spelling = PP.getSpelling(Tok, Buf, &Invalid);
  if (Tok.is(tok::numeric_constant)) {
    // By type and value, '#' and the <expr-primary> (42, 0x2a: #Li42E); a
    // user-defined literal as written.
    QualType T;
    APValue V;
    if (!Invalid && TokenSequence::getNumericLiteralValue(C, Spelling, T, V))
      appendConstant(MC, Out, T, V);
    else
      Out += Spelling;
    return;
  }
  if (Tok.isOneOf(tok::char_constant, tok::wide_char_constant,
                  tok::utf8_char_constant, tok::utf16_char_constant,
                  tok::utf32_char_constant)) {
    if (Invalid || !appendCharLiteral(C, PP, MC, Out, Tok, Spelling))
      Out += Spelling;
    return;
  }
  // A punctuator by its primary spelling (digraphs, 'and', 'bitor', ...);
  // identifiers, keywords and string literals as written.
  if (const char *P = tok::getPunctuatorSpelling(Tok.getKind()))
    Out += P;
  else if (const IdentifierInfo *II = Tok.getIdentifierInfo())
    Out += II->getName();
  else
    Out += Spelling;
}

/// One step of FNV-1a 64.
static uint64_t fnv1a(uint64_t H, uint64_t Value) {
  return (H ^ Value) * 0x100000001b3ULL;
}

/// The FNV-1a 64 hash of the canonical spellings of \p Toks joined by
/// single spaces.
static uint64_t hashTokens(Sema &S, ArrayRef<Token> Toks) {
  ASTContext &C = S.getASTContext();
  Preprocessor &PP = S.getPreprocessor();
  std::unique_ptr<ItaniumMangleContext> MC(
      ItaniumMangleContext::create(C, C.getDiagnostics()));
  std::string Bytes;
  for (const Token &Tok : Toks) {
    if (!Bytes.empty())
      Bytes += ' ';
    if (const ConstantExpr *CE = TokenSequence::getBoundValue(Tok))
      appendBoundToken(*MC, Bytes, CE, TokenSequence::isEntityToken(Tok));
    else
      appendTokenSpelling(C, PP, *MC, Bytes, Tok);
  }
  uint64_t H = 0xcbf29ce484222325ULL;
  for (unsigned char B : Bytes)
    H = fnv1a(H, B);
  return H;
}

/// The ABI tag \p Kind ("inj", "dis") followed by 16 hex digits of \p Hash.
static std::string contentTag(StringRef Kind, uint64_t Hash) {
  std::string Tag;
  llvm::raw_string_ostream(Tag) << Kind << llvm::format_hex_no_prefix(Hash, 16);
  return Tag;
}

std::string SemaTokenInjection::computeAddedMemberTag(ArrayRef<Token> Toks) {
  return contentTag("inj", hashTokens(SemaRef, Toks));
}

void SemaTokenInjection::tagDiscardedEntity(Decl *D, ArrayRef<Token> Toks) {
  if (auto *TD = dyn_cast<TemplateDecl>(D))
    D = TD->getTemplatedDecl();
  // What has a symbol name of its own or is part of others' names.
  auto *ND = dyn_cast_or_null<NamedDecl>(D);
  if (!ND || !ND->getDeclName() || !isa<FunctionDecl, VarDecl, TagDecl>(ND))
    return;
  uint64_t H = hashTokens(SemaRef, Toks);
  // Entities discarded in one scope with equal declarations are different
  // entities too: each one after the first is numbered.
  const DeclContext *Scope =
      ND->getDeclContext()->getRedeclContext()->getPrimaryContext();
  if (unsigned Earlier = DiscardedInScope[{Scope, H}]++)
    H = fnv1a(H, Earlier);
  std::string Tag = contentTag("dis", H);
  for (Decl *R : ND->redecls())
    addAbiTag(getASTContext(), cast<NamedDecl>(R), Tag);
}
