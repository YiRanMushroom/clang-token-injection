//===--- TokenInjectionView.cpp - The generated view ----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The generated view (-fprint-generated): what
// blocks, macros, decorators and replace produced, as C++ source to read.
// The declarations are printed by the declaration printer from the AST, so
// that a type is the actual type (a specialization's double, not T); the
// records of the final class definitions (TokenInjectionDump.cpp) say which
// members were added and by whom. The view is not compiled.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/PrettyPrinter.h"
#include "clang/AST/Stmt.h"
#include "clang/AST/StmtTokenInjection.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/Basic/SourceManager.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>
#include <optional>

using namespace clang;

struct TokenInjectionDump::View final : PrintingCallbacks {
  TokenInjectionDump &D;
  raw_ostream &Out;
  const SourceManager &SM;
  PrintingPolicy Policy;
  /// The directory of the source file: the comments name files from it.
  SmallString<128> Dir;
  /// The classes printed.
  llvm::DenseSet<const CXXRecordDecl *> Printed;
  /// Where each generated or changed declaration is (printGeneratedView).
  SmallVectorImpl<ViewEntry> *Entries = nullptr;
  void entry(const Decl *X, ViewEntry::EntryKind Kind = ViewEntry::Changed) {
    if (Entries)
      Entries->push_back({Out.tell(), viewKey(X), Kind});
  }
  /// The namespaces open, outermost first: declarations of one namespace
  /// that follow each other share them.
  SmallVector<const NamespaceDecl *, 4> Open;
  /// The comment above the declarations printed last at namespace scope: a
  /// run of declarations of one origin has one.
  std::string LastNote;

  /// Opens the namespaces \p NS (outermost first), closing those of Open
  /// that are not among them.
  void openNamespaces(ArrayRef<const NamespaceDecl *> NS) {
    unsigned Common = 0;
    while (Common < Open.size() && Common < NS.size() &&
           Open[Common] == NS[Common])
      ++Common;
    if (Common != Open.size() || Common != NS.size())
      LastNote.clear();
    for (; Open.size() > Common; Open.pop_back())
      Out << "}\n";
    Out << '\n';
    for (const NamespaceDecl *N : NS.drop_front(Common)) {
      Out << (N->isInline() ? "inline namespace " : "namespace ");
      if (!N->isAnonymousNamespace())
        Out << N->getName() << ' ';
      Out << "{\n";
      Open.push_back(N);
    }
  }

  View(TokenInjectionDump &D, raw_ostream &Out)
      : D(D), Out(Out), SM(D.Ctx.getSourceManager()),
        Policy(D.Ctx.getPrintingPolicy()) {
    Policy.Callbacks = this;
    Policy.Bool = true;
    Policy.SuppressImplicitBase = true;
    // Each entity is spelled one way, so that a text search finds every use.
    Policy.GlobalScopeQualifiedNames = true;
    if (OptionalFileEntryRef F = SM.getFileEntryRefForID(SM.getMainFileID()))
      Dir = llvm::sys::path::parent_path(F->getName());
  }

  /// "<file>:<line>" of \p Loc, the file named from Dir.
  std::string where(SourceLocation Loc) const {
    PresumedLoc PL = SM.getPresumedLoc(SM.getFileLoc(Loc));
    if (PL.isInvalid())
      return "<unknown>";
    return (Twine(relative(PL.getFilename())) + ":" + Twine(PL.getLine()))
        .str();
  }
  std::string relative(StringRef Path) const {
    using namespace llvm::sys;
    if (Dir.empty() || path::is_absolute(Path) != path::is_absolute(Dir)) {
      SmallString<128> R(Path);
      path::remove_dots(R, /*remove_dot_dot=*/false);
      return std::string(R);
    }
    auto P = path::begin(Path), PE = path::end(Path);
    auto D = path::begin(Dir), DE = path::end(Dir);
    for (; P != PE && D != DE && *P == *D; ++P, ++D)
      ;
    SmallString<128> R;
    for (; D != DE; ++D)
      path::append(R, "..");
    for (; P != PE; ++P)
      path::append(R, *P);
    return std::string(R);
  }

  // PrintingCallbacks.

  /// Blocks and macro declarations are not printed again.
  bool commentUnnameable() const override { return true; }

  /// The names written into the temporary streams the printers announce
  /// (startedTemporary), by stream, at their offsets there.
  mutable llvm::DenseMap<const raw_ostream *, SmallVector<ViewEntry, 2>>
      Temporaries;

  /// Where each name the view writes is: a name written into a temporary
  /// stream has its place once its text is written to the view (template
  /// arguments); names written into a temporary string no printer announces
  /// (a function's declarator) have none.
  void printingName(raw_ostream &OS, const NamedDecl *ND) const override {
    if (!Entries)
      return;
    if (&OS == &Out)
      Entries->push_back({Out.tell(), viewKey(ND), ViewEntry::Reference});
    else if (auto It = Temporaries.find(&OS); It != Temporaries.end())
      It->second.push_back({OS.tell(), viewKey(ND), ViewEntry::Reference});
  }

  void startedTemporary(const raw_ostream &Temp) const override {
    if (Entries)
      Temporaries[&Temp].clear();
  }

  void movedTemporary(const raw_ostream &Temp, raw_ostream &To,
                      uint64_t At) const override {
    auto It = Temporaries.find(&Temp);
    if (It == Temporaries.end())
      return;
    SmallVector<ViewEntry, 2> Moved = std::move(It->second);
    Temporaries.erase(It);
    auto Outer = Temporaries.find(&To);
    for (ViewEntry &E : Moved) {
      E.Offset += At;
      if (&To == &Out)
        Entries->push_back(std::move(E));
      else if (Outer != Temporaries.end())
        Outer->second.push_back(std::move(E));
    }
  }

  bool skipDecl(const Decl *X) const override {
    if (isa<ConstevalBlockDecl>(X))
      return true;
    if (const auto *TD = dyn_cast<TemplateDecl>(X))
      X = TD->getTemplatedDecl();
    return X && X->hasAttr<TIMacroAttr>();
  }

  /// The binding of a template parameter in injected tokens
  /// (SemaTokenInjection::bindTemplateParameter): a typedef of the argument
  /// that belongs to no scope.
  bool printAsUnderlying(const TypedefNameDecl *TD) const override {
    return TD->isImplicit() && isa<TranslationUnitDecl>(TD->getDeclContext()) &&
           !TD->getLexicalDeclContext()->containsDecl(
               const_cast<TypedefNameDecl *>(TD));
  }

  // Origins.

  /// The origin of what is located at \p Loc, if token injection made it
  /// (the innermost expansion that is not a preprocessor macro's).
  std::optional<Origin> generated(SourceLocation Loc) const {
    for (; Loc.isMacroID(); Loc = SM.getImmediateMacroCallerLoc(Loc)) {
      if (SM.isMacroArgExpansion(Loc))
        continue;
      FileID FID = SM.getFileID(Loc);
      const SrcMgr::ExpansionInfo &E = SM.getSLocEntry(FID).getExpansion();
      if (E.getKind() == SrcMgr::ExpansionKind::Macro)
        continue;
      return D.originOf(E.getExpansionLocStart(), FID,
                        E.getKind() == SrcMgr::ExpansionKind::MacroCall);
    }
    return std::nullopt;
  }

  /// The innermost macro call whose expansion holds \p Loc, if any.
  std::optional<Origin> enclosingMacroCall(SourceLocation Loc) const {
    for (; Loc.isMacroID(); Loc = SM.getImmediateMacroCallerLoc(Loc)) {
      if (SM.isMacroArgExpansion(Loc))
        continue;
      FileID FID = SM.getFileID(Loc);
      const SrcMgr::ExpansionInfo &E = SM.getSLocEntry(FID).getExpansion();
      if (E.getKind() == SrcMgr::ExpansionKind::MacroCall)
        return D.originOf(E.getExpansionLocStart(), FID, /*MacroCall=*/true);
    }
    return std::nullopt;
  }

  /// "generated by @with_id (a.cpp:4)", "from square! (a.cpp:9)", followed
  /// by the macro calls that produced the producer, innermost first:
  /// "generated by lib::bind (a.cpp:3), from register_jar! (a.cpp:9)".
  std::string describe(const Origin &O) const {
    std::string Text;
    switch (O.Kind) {
    case Origin::Decorated:
      Text = "generated by @" + O.Decorator;
      break;
    case Origin::Macro: {
      std::string Name = O.Decorator.empty() ? O.Who : O.Decorator;
      if (!StringRef(Name).ends_with("!"))
        Name += '!';
      Text = "from " + Name;
      break;
    }
    case Origin::Injected:
      Text = "generated by " +
             (O.Who == "<consteval-block>" || O.Who == "<injection>"
                  ? std::string("consteval block")
                  : O.Who);
      break;
    }
    Text += " (" + where(O.Where) + ")";
    // The block that queued the code, or the macro call or decorator that
    // made it, may itself come from the expansion of a macro call.
    SourceLocation Producer = O.Kind == Origin::Injected ? O.Block : O.Where;
    if (std::optional<Origin> Outer = enclosingMacroCall(Producer))
      Text += ", " + describe(*Outer);
    return Text;
  }

  void comment(StringRef Text) { Out << "// " << Text << '\n'; }

  /// The comment of a body or initializer that replace set.
  void replacedComment(const Decl *X) {
    const DeclEdits *E = D.editsOf(X);
    if (!E || !E->Replaced)
      return;
    // Only the declaration's own decorators replace it: the one
    // that did, where it is written.
    std::string Who = E->ByWho;
    SourceLocation Where = E->ByWhere;
    const Decl *T = X;
    if (const auto *TD = dyn_cast<TemplateDecl>(X))
      T = TD->getTemplatedDecl();
    if (const auto *A = T->getAttr<TIDecoratorsAttr>())
      for (const Expr *Dec : A->decorators())
        if (calleeName(Dec) == Who) {
          Who = "@" + Who;
          Where = Dec->getBeginLoc();
          break;
        }
    comment((Twine(E->Replaced == 1 ? "body" : "initializer") + " set by " +
             Who + " (" + where(Where) + ")")
                .str());
  }

  // Printing.

  /// The tokens of the body of \p X if it is printed from them: a body read
  /// at the instantiation that was not instantiated (an unused member of a
  /// specialization); null otherwise.
  static const TokenSequence *uninstantiatedBody(const Decl *X,
                                                 bool DeclarationOnly) {
    const FunctionDecl *FD = X->getAsFunction();
    const auto *Body = FD && !DeclarationOnly
                           ? dyn_cast_or_null<CompoundStmt>(FD->getBody())
                           : nullptr;
    if (!Body || Body->size() != 1)
      return nullptr;
    const auto *K = dyn_cast<InjectedTokensStmt>(Body->body_front());
    if (!K || K->getGenerator() || K->getTokens()->empty() ||
        !K->getTokens()->tokens().front().is(tok::l_brace))
      return nullptr;
    return K->getTokens();
  }

  /// The comment above a member printed from its tokens.
  void uninstantiatedComment(const Decl *X, bool DeclarationOnly) {
    if (uninstantiatedBody(X, DeclarationOnly))
      comment("not instantiated");
  }

  /// The template arguments of \p Spec by the names of the template
  /// parameters they are for (those of the partial specialization it was
  /// instantiated from, if any). A pack is left out: its name stays as
  /// written.
  static void argumentsByName(const ClassTemplateSpecializationDecl &Spec,
                              llvm::StringMap<const TemplateArgument *> &Args) {
    auto From = Spec.getSpecializedTemplateOrPartial();
    const TemplateParameterList *Params =
        isa<ClassTemplatePartialSpecializationDecl *>(From)
            ? cast<ClassTemplatePartialSpecializationDecl *>(From)
                  ->getTemplateParameters()
            : cast<ClassTemplateDecl *>(From)->getTemplateParameters();
    ArrayRef<TemplateArgument> A =
        Spec.getTemplateInstantiationArgs().asArray();
    for (unsigned I = 0; I != Params->size() && I != A.size(); ++I) {
      const NamedDecl *Param = Params->getParam(I);
      if (!Param->isTemplateParameterPack() && Param->getIdentifier())
        Args[Param->getName()] = &A[I];
    }
  }

  /// The tokens \p Toks of a body that was not instantiated, of a member of
  /// \p DC: each identifier that names a template parameter of the
  /// specialization \p DC (not a member name, after '.', '->' or '::') as
  /// its argument in the one form; the rest as the library wrote it.
  void printUninstantiated(const TokenSequence &Toks, const DeclContext *DC) {
    llvm::StringMap<const TemplateArgument *> Args;
    if (const auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(DC))
      argumentsByName(*Spec, Args);
    ArrayRef<Token> T = Toks.tokens();
    size_t Start = 0;
    for (size_t I = 0; I != T.size(); ++I) {
      if (!T[I].is(tok::identifier) ||
          (I && T[I - 1].isOneOf(tok::period, tok::arrow, tok::coloncolon)))
        continue;
      const TemplateArgument *A = Args.lookup(TokenSequence::spelling(T[I]));
      if (!A)
        continue;
      printTokens(T.slice(Start, I - Start));
      if (I && !TokenSequence::followsDirectly(D.Ctx, T[I - 1], T[I]))
        Out << ' ';
      A->print(Policy, Out, /*IncludeType=*/false);
      if (I + 1 != T.size() &&
          !TokenSequence::followsDirectly(D.Ctx, T[I], T[I + 1]))
        Out << ' ';
      Start = I + 1;
    }
    if (Start == 0)
      Toks.print(Out);
    else
      printTokens(T.drop_front(Start));
  }

  void printTokens(ArrayRef<Token> T) {
    if (!T.empty())
      TokenSequence::create(D.Ctx, T, /*MarkJoints=*/false)->print(Out);
  }

  /// \p X as a declaration, without its body if \p DeclarationOnly, with
  /// its terminator.
  void printDecl(const Decl *X, PrintingPolicy P, bool DeclarationOnly) {
    const FunctionDecl *FD = X->getAsFunction();
    if (const TokenSequence *Body = uninstantiatedBody(X, DeclarationOnly)) {
      P.TerseOutput = true;
      X->print(Out, P);
      Out << ' ';
      printUninstantiated(*Body, X->getDeclContext());
      Out << '\n';
      return;
    }
    if (DeclarationOnly)
      P.TerseOutput = true;
    X->print(Out, P);
    // The statement printer ends a body with a newline.
    if (!FD || DeclarationOnly || !FD->doesThisDeclarationHaveABody() ||
        FD->isDefaulted())
      Out << ";\n";
  }

  /// Whether \p X, a member of an instantiated specialization of a class
  /// template, is printed as a declaration: a member function the
  /// translation unit did not use. The members of an explicit specialization
  /// have their bodies.
  static bool declarationOnly(const CXXRecordDecl *Class, const Decl *X) {
    const auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(Class);
    if (!Spec || Spec->getSpecializationKind() == TSK_ExplicitSpecialization)
      return false;
    const auto *FD = dyn_cast<FunctionDecl>(X);
    return FD && !FD->isUsed(/*CheckUsedAttr=*/false) && !FD->isReferenced();
  }

  /// The head of \p Class up to its '{': its template head, its key and
  /// name, and its bases.
  void printClassHead(const CXXRecordDecl *Class) {
    PrintingPolicy HP = Policy;
    HP.SuppressTagKeyword = true;
    const TemplateParameterList *Params = nullptr;
    if (const auto *P = dyn_cast<ClassTemplatePartialSpecializationDecl>(Class))
      Params = P->getTemplateParameters();
    else if (isa<ClassTemplateSpecializationDecl>(Class))
      Out << "template <> ";
    else if (const ClassTemplateDecl *CT = Class->getDescribedClassTemplate())
      Params = CT->getTemplateParameters();
    if (Params) {
      Out << "template <";
      for (unsigned I = 0, N = Params->size(); I != N; ++I) {
        if (I)
          Out << ", ";
        Params->getParam(I)->print(Out, HP);
      }
      Out << "> ";
    }
    Out << Class->getKindName() << ' ';
    // The class is printed at global scope: a class of a namespace or class
    // is named with its scope, one at global scope as it was declared.
    bool Qualified =
        !Class->getDeclContext()->getRedeclContext()->isTranslationUnit();
    if (const auto *CTS = dyn_cast<ClassTemplateSpecializationDecl>(Class))
      CTS->getNameForDiagnostic(Out, HP, Qualified);
    else if (Qualified)
      Class->printQualifiedName(Out, HP);
    else
      Class->printName(Out, HP);
    if (Class->hasAttr<FinalAttr>())
      Out << " final";
    bool First = true;
    for (const CXXBaseSpecifier &B : Class->bases()) {
      Out << (First ? " : " : ", ");
      if (B.getAccessSpecifierAsWritten() != AS_none)
        Out << getAccessSpelling(B.getAccessSpecifierAsWritten()) << ' ';
      if (B.isVirtual())
        Out << "virtual ";
      B.getType().print(Out, HP);
      if (B.isPackExpansion())
        Out << "...";
      First = false;
    }
  }

  /// The members of \p Class, a run of members of one origin under its
  /// comment.
  void printMembers(const CXXRecordDecl *Class) {
    AccessSpecifier Cur = Class->isClass() ? AS_private : AS_public;
    // The comment above a run of members of one origin.
    std::string Last;
    // struct { ... } x;: the class is printed with the declarator.
    SmallVector<Decl *, 2> Group;
    auto Flush = [&] {
      if (Group.empty())
        return;
      Decl::printGroup(Group.data(), Group.size(), Out, Policy);
      Out << ";\n";
      Group.clear();
    };
    for (Decl *M : Class->decls()) {
      if (M->isImplicit() || skipDecl(M) ||
          isa<AccessSpecDecl, IndirectFieldDecl, EmptyDecl>(M))
        continue;
      if (!Group.empty()) {
        if (const auto *VD = dyn_cast<ValueDecl>(M))
          if (VD->getType()->getAsTagDecl() == Group.front()) {
            Group.push_back(M);
            continue;
          }
        Flush();
      }
      AccessSpecifier AS = M->getAccess();
      if (AS != AS_none && AS != Cur) {
        Out << getAccessSpelling(AS) << ":\n";
        Cur = AS;
        Last.clear();
      }
      std::string Note;
      if (auto It = D.AddedBy.find(key(M)); It != D.AddedBy.end())
        Note = describe(It->second);
      if (Note != Last && !Note.empty())
        comment(Note);
      Last = Note;
      replacedComment(M);
      if (const auto *TD = dyn_cast<TagDecl>(M); TD && !TD->isFreeStanding()) {
        Group.push_back(M);
        continue;
      }
      // A member a block or decorator injected has its body, used or not.
      bool DeclarationOnly = Note.empty() && declarationOnly(Class, M);
      uninstantiatedComment(M, DeclarationOnly);
      // A member written in the class has its place too, for the names of
      // the view: it is not shown as generated.
      bool Changed = !Note.empty() || (D.editsOf(M) && D.editsOf(M)->Replaced);
      entry(M, Changed ? ViewEntry::Changed : ViewEntry::Shown);
      printDecl(M, Policy, DeclarationOnly);
    }
    Flush();
  }

  /// \p Class whole; \p Note: the comment of a class that was generated.
  void printClass(const CXXRecordDecl *Class, StringRef Note = {}) {
    Printed.insert(Class);
    // A class is printed at namespace scope, by its qualified name.
    openNamespaces({});
    LastNote.clear();
    if (!Note.empty())
      comment(Note);
    if (const DeclEdits *CE = D.editsOf(Class); CE && !CE->BaseNotes.empty())
      comment(CE->BaseNotes);
    entry(Class);
    printClassHead(Class);
    Out << " {\n";
    printMembers(Class);
    Out << "};\n";
  }

  /// The origins of what token injection put in the body \p S (macro calls,
  /// injected statements, blocks), in order, each once.
  void bodyOrigins(const Stmt *S, SmallVectorImpl<std::string> &Notes) {
    if (!S)
      return;
    if (const auto *DS = dyn_cast<DeclStmt>(S)) {
      for (const Decl *X : DS->decls())
        if (isa<ConstevalBlockDecl>(X)) {
          std::string Note =
              "generated by consteval block (" + where(X->getLocation()) + ")";
          if (!llvm::is_contained(Notes, Note))
            Notes.push_back(Note);
        }
    }
    if (std::optional<Origin> O = generated(S->getBeginLoc())) {
      std::string Note = describe(*O);
      if (!llvm::is_contained(Notes, Note))
        Notes.push_back(Note);
      return;
    }
    for (const Stmt *C : S->children())
      bodyOrigins(C, Notes);
  }

  /// A declaration at namespace scope (or a member of a class that was not
  /// changed): printed if token injection made it, replace changed it, or
  /// its body has generated code.
  void printOther(const Decl *X) {
    // A member of a class: its qualified name; at namespace scope: in its
    // namespaces.
    PrintingPolicy P = Policy;
    const DeclContext *DC = X->getDeclContext();
    P.FullyQualifiedName = DC->isRecord();
    SmallVector<const NamespaceDecl *, 2> Namespaces;
    for (; DC && !DC->isRecord(); DC = DC->getParent())
      if (const auto *NS = dyn_cast<NamespaceDecl>(DC))
        Namespaces.push_back(NS);
    std::optional<Origin> O = generated(X->getLocation());
    const DeclEdits *E = D.editsOf(X);
    bool Replaced = E && E->Replaced;
    SmallVector<std::string, 2> Notes;
    if (!O && !Replaced)
      if (const FunctionDecl *FD = X->getAsFunction();
          FD && FD->doesThisDeclarationHaveABody())
        bodyOrigins(FD->getBody(), Notes);
    if (!O && !Replaced && Notes.empty())
      return;
    std::reverse(Namespaces.begin(), Namespaces.end());
    openNamespaces(Namespaces);
    std::string Note = O ? describe(*O) : "";
    if (!Note.empty() && Note != LastNote)
      comment(Note);
    LastNote = Note;
    replacedComment(X);
    for (const std::string &N : Notes)
      comment(N);
    uninstantiatedComment(X, /*DeclarationOnly=*/false);
    entry(X);
    printDecl(X, P, /*DeclarationOnly=*/false);
  }

  /// A class that is only declared, never defined (a tag type): its first
  /// declaration is the one place it has, printed if it was generated. A
  /// class defined somewhere is printed at its definition.
  void printDeclarationOnly(const Decl *X, const CXXRecordDecl *Class) {
    if (!Class->getDefinition() && X->isFirstDecl())
      printOther(X);
  }

  /// What the translation unit declared itself (nothing is loaded from a
  /// module file).
  void walk(const DeclContext *DC) {
    for (Decl *X : DC->noload_decls()) {
      if (X->isImplicit() || X->isFromASTFile() || skipDecl(X))
        continue;
      if (isa<NamespaceDecl, LinkageSpecDecl, ExportDecl>(X)) {
        walk(cast<DeclContext>(X));
        continue;
      }
      if (const auto *CTD = dyn_cast<ClassTemplateDecl>(X)) {
        if (!CTD->isThisDeclarationADefinition()) {
          printDeclarationOnly(CTD, CTD->getTemplatedDecl());
          continue;
        }
        const CXXRecordDecl *Pattern = CTD->getTemplatedDecl();
        if (D.ChangedSet.count(Pattern))
          printClass(Pattern);
        else
          walk(Pattern);
        // The specializations it made; explicit ones are printed where they
        // are declared.
        for (const ClassTemplateSpecializationDecl *S : CTD->specializations())
          if (S->getSpecializationKind() != TSK_ExplicitSpecialization &&
              S->isThisDeclarationADefinition() && D.ChangedSet.count(S))
            printClass(S);
        continue;
      }
      if (const auto *RD = dyn_cast<CXXRecordDecl>(X)) {
        if (RD->isLambda())
          continue;
        if (!RD->isThisDeclarationADefinition()) {
          printDeclarationOnly(RD, RD);
          continue;
        }
        if (std::optional<Origin> O = generated(RD->getLocation()))
          printClass(RD, describe(*O));
        else if (D.ChangedSet.count(RD))
          printClass(RD);
        else
          walk(RD);
        continue;
      }
      if (isa<FieldDecl, AccessSpecDecl, IndirectFieldDecl, EmptyDecl,
              FriendDecl, StaticAssertDecl, UsingDirectiveDecl>(X))
        continue;
      printOther(X);
    }
  }
};

std::string TokenInjectionDump::viewKey(const Decl *D) {
  std::string K = entityName(D);
  if (const FunctionDecl *FD = D->getAsFunction())
    K += " " + FD->getType().getCanonicalType().getAsString();
  return K;
}

void TokenInjectionDump::printGeneratedView(
    raw_ostream &Out, StringRef Source, SmallVectorImpl<ViewEntry> *Entries) {
  Out << "// Generated view of " << Source
      << ": what blocks, macros and decorators produced. Not compiled.\n";
  View V(*this, Out);
  V.Entries = Entries;
  V.walk(Ctx.getTranslationUnitDecl());
  // The classes changed here that walk does not reach: the specializations
  // of the templates of a module.
  for (const CXXRecordDecl *C : Changed)
    if (!V.Printed.count(C) && !C->isFromASTFile())
      V.printClass(C);
  V.openNamespaces({});
}
