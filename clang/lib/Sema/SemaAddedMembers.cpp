//===--- SemaAddedMembers.cpp - Symbol names of added members -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The content tags of added members (T4-HASH; the GCC fork's
// IMPLEMENTATION_NOTES, "Symbol names of added members", whose specification
// for another compiler this follows): a member that metaprogramming adds to
// a class attached to the global module keeps its external linkage, but its
// name carries the ABI tag "inj" followed by 16 hex digits of the FNV-1a 64
// hash of the canonical spellings of the tokens of the added
// member-declaration, joined by single spaces. The parser finds the added
// member-declarations and their tokens (ParseAddedMembers.cpp).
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

/// Whether the members added to \p RD carry the content tag (GCC
/// cp_added_tagged_class_p): a named class with external linkage, not
/// attached to a named module (defined once there; an importer calls the
/// added members). A local class, a class in an unnamed namespace or inside
/// an unnamed class is left alone before its linkage is computed (an unnamed
/// class may get a name for linkage purposes later).
static bool isTaggedClass(const CXXRecordDecl *RD) {
  for (const DeclContext *DC = RD; DC; DC = DC->getParent()) {
    if (DC->isFunctionOrMethod())
      return false;
    if (const auto *R = dyn_cast<RecordDecl>(DC); R && !R->getIdentifier())
      return false;
    if (const auto *NS = dyn_cast<NamespaceDecl>(DC);
        NS && NS->isAnonymousNamespace())
      return false;
  }
  return !RD->isInNamedModule() && RD->isExternallyVisible();
}

/// The declaration made by \p D that carries the content tag, if any (GCC
/// cp_added_tag_target): non-virtual member functions other than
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

void SemaTokenInjection::onAddedMemberDeclaration(CXXRecordDecl *Class,
                                                  ArrayRef<Decl *> Decls,
                                                  ArrayRef<Token> Toks) {
  ASTContext &C = getASTContext();
  if (Toks.empty() || !C.getTargetInfo().getCXXABI().isItaniumFamily() ||
      !isTaggedClass(Class))
    return;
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
    return;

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
  for (NamedDecl *T : Targets)
    addAbiTag(C, T, Tag);
}

std::string SemaTokenInjection::computeAddedMemberTag(ArrayRef<Token> Toks) {
  ASTContext &C = getASTContext();
  Preprocessor &PP = SemaRef.getPreprocessor();
  std::unique_ptr<ItaniumMangleContext> MC(
      ItaniumMangleContext::create(C, C.getDiagnostics()));
  // '#' and the <template-arg> of a constant (Itanium; floating values as
  // the bits of the target format).
  auto AppendConstant = [&](std::string &Out, QualType T, const APValue &V) {
    llvm::raw_string_ostream OS(Out);
    OS << '#';
    MC->mangleTemplateArgValue(T, V, OS);
  };

  std::string Bytes;
  SmallString<64> Buf;
  for (const Token &Tok : Toks) {
    if (!Bytes.empty())
      Bytes += ' ';
    // An entity token: '^^' and the Itanium <reflection> of the entity (the
    // operand of 'L' 'Dm' ... 'E'); a value token: its <template-arg>.
    if (const ConstantExpr *CE = TokenSequence::getBoundValue(Tok)) {
      if (TokenSequence::isEntityToken(Tok)) {
        std::string M;
        llvm::raw_string_ostream OS(M);
        MC->mangleTemplateArgValue(CE->getType(), CE->getAPValueResult(), OS);
        StringRef R(M);
        R.consume_front("LDm");
        R.consume_back("E");
        Bytes += "^^";
        Bytes += R;
      } else {
        AppendConstant(Bytes, CE->getType(), CE->getAPValueResult());
      }
      continue;
    }
    if (Tok.isAnnotation()) {
      // A wire token, an element: as printed (not compiler-independent,
      // KNOWN_ISSUES 461 of the GCC fork).
      llvm::raw_string_ostream OS(Bytes);
      TokenSequence::create(C, Tok)->print(OS, C);
      continue;
    }
    bool Invalid = false;
    Buf.clear();
    StringRef Spelling = PP.getSpelling(Tok, Buf, &Invalid);
    if (Tok.is(tok::numeric_constant)) {
      // By type and value, '#' and the <expr-primary> (42, 0x2a: #Li42E); a
      // user-defined literal as written.
      QualType T;
      APValue V;
      if (!Invalid && TokenSequence::getNumericLiteralValue(C, Spelling, T, V))
        AppendConstant(Bytes, T, V);
      else
        Bytes += Spelling;
      continue;
    }
    if (Tok.isOneOf(tok::char_constant, tok::wide_char_constant,
                    tok::utf8_char_constant, tok::utf16_char_constant,
                    tok::utf32_char_constant) &&
        !Invalid) {
      // '#' and the <expr-primary> of the character, then the ud-suffix.
      // The literal was diagnosed when it was lexed.
      DiagnosticsEngine &Diags = C.getDiagnostics();
      bool Suppressed = Diags.getSuppressAllDiagnostics();
      Diags.setSuppressAllDiagnostics(true);
      CharLiteralParser L(Spelling.begin(), Spelling.end(), Tok.getLocation(),
                          PP, Tok.getKind());
      Diags.setSuppressAllDiagnostics(Suppressed);
      if (L.hadError()) {
        Bytes += Spelling;
        continue;
      }
      QualType T = L.isWide()    ? C.WideCharTy
                   : L.isUTF8()  ? (C.getLangOpts().Char8 ? C.Char8Ty : C.CharTy)
                   : L.isUTF16() ? C.Char16Ty
                   : L.isUTF32() ? C.Char32Ty
                   : L.isMultiChar() ? C.IntTy
                                     : C.CharTy;
      llvm::APSInt V(llvm::APInt(C.getIntWidth(T), L.getValue(),
                                 /*isSigned=*/true),
                     T->isUnsignedIntegerType());
      AppendConstant(Bytes, T, APValue(V));
      Bytes += L.getUDSuffix();
      continue;
    }
    // A punctuator by its primary spelling (digraphs, 'and', 'bitor', ...);
    // identifiers, keywords and string literals as written.
    if (const char *P = tok::getPunctuatorSpelling(Tok.getKind()))
      Bytes += P;
    else if (const IdentifierInfo *II = Tok.getIdentifierInfo())
      Bytes += II->getName();
    else
      Bytes += Spelling;
  }

  // FNV-1a 64.
  uint64_t H = 0xcbf29ce484222325ULL;
  for (unsigned char B : Bytes) {
    H ^= B;
    H *= 0x100000001b3ULL;
  }
  std::string Tag;
  llvm::raw_string_ostream(Tag) << "inj" << llvm::format_hex_no_prefix(H, 16);
  return Tag;
}
