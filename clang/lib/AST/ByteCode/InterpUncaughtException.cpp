//===--- InterpUncaughtException.cpp - Describing an uncaught exception --===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The note for an exception that leaves a constant evaluation: the thrown
// object described by its what(), its text or its value, and for a
// std::meta::exception the entity and place it carries.
//
//===----------------------------------------------------------------------===//

#include "Context.h"
#include "Function.h"
#include "Interp.h"
#include "InterpFrame.h"
#include "InterpStack.h"
#include "InterpState.h"
#include "Pointer.h"
#include "PrimType.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/CXXInheritance.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/SourceManager.h"

using namespace clang;
using namespace clang::interp;

namespace clang {
namespace interp {

/// The member function 'what()' of \p RD or of one of its bases: no
/// parameters, returning a pointer to a narrow character type.
static const CXXMethodDecl *findWhat(const CXXRecordDecl *RD,
                                     const IdentifierInfo *What) {
  if (!RD || !RD->hasDefinition())
    return nullptr;
  RD = RD->getDefinition();
  for (const NamedDecl *ND : RD->lookup(What)) {
    const auto *MD = dyn_cast<CXXMethodDecl>(ND->getUnderlyingDecl());
    if (!MD || MD->isStatic() || MD->getNumParams() != 0)
      continue;
    QualType RT = MD->getReturnType();
    if (RT->isPointerType() && (RT->getPointeeType()->isCharType() ||
                                RT->getPointeeType()->isChar8Type()))
      return MD;
  }
  for (const CXXBaseSpecifier &B : RD->bases())
    if (const CXXMethodDecl *MD =
            findWhat(B.getType()->getAsCXXRecordDecl(), What))
      return MD;
  return nullptr;
}

/// Whether \p T is a specialization of std::basic_string.
static bool isStdString(QualType T) {
  const CXXRecordDecl *RD = T->getAsCXXRecordDecl();
  return RD && RD->isInStdNamespace() && RD->getIdentifier() &&
         RD->getName() == "basic_string";
}

/// The NUL-terminated narrow string \p P points to.
static std::optional<std::string> readCString(const Pointer &P) {
  if (P.isStringPointer()) {
    const StringLiteral *Lit = P.asStringPointer().getLiteral();
    int64_t Off = P.getByteOffset();
    if (Lit->getCharByteWidth() != 1 || Off < 0 ||
        static_cast<uint64_t>(Off) > Lit->getByteLength())
      return std::nullopt;
    StringRef Rest = Lit->getBytes().substr(Off);
    return Rest.substr(0, Rest.find('\0')).str();
  }
  if (!P.isBlockPointer() || !P.isLive() || P.isDummy() ||
      !P.getFieldDesc()->isPrimitiveArray())
    return std::nullopt;
  PrimType ElemT = P.getFieldDesc()->getPrimType();
  if (ElemT != PT_Sint8 && ElemT != PT_Uint8)
    return std::nullopt;
  std::string Str;
  for (unsigned I = P.getIndex(), N = P.getNumElems(); I < N; ++I) {
    Pointer Elem = P.atIndex(I);
    if (!Elem.isInitialized())
      return std::nullopt;
    char C;
    FIXED_SIZE_INT_TYPE_SWITCH(ElemT, {
      C = static_cast<char>(static_cast<uint32_t>(Elem.deref<T>()));
    });
    if (C == 0)
      return Str;
    Str += C;
  }
  return std::nullopt;
}

/// Calls \p Func, a member function without parameters, on \p This, with the
/// thrown exception set aside and diagnostics off; \p Read reads its result,
/// of type \p Result, off the stack. A call that fails or throws reads
/// nothing.
static void callAside(InterpState &S, CodePtr OpPC, const Function *Func,
                      const Pointer &This, PrimType Result,
                      llvm::function_ref<void()> Read) {
  std::unique_ptr<ThrowValue> Thrown = std::move(S.ThrownValue);
  size_t StackSize = S.Stk.size();
  PushIgnoreDiags(S);
  S.Stk.push<Pointer>(This);
  bool Success =
      Func->isVirtual() ? CallVirt(S, OpPC, Func, 0) : Call(S, OpPC, Func, 0);
  if (Success && !S.ThrownValue && S.Stk.size() == StackSize + primSize(Result))
    Read();
  while (S.Stk.size() > StackSize)
    S.Stk.discardSlow();
  PopIgnoreDiags(S);
  S.ThrownValue = std::move(Thrown);
}

/// The thrown class object as an object of its class \p Base or of its base
/// class \p Base, as a handler of that class would bind it: by the
/// non-virtual base offset, as catchException does. An ambiguous or virtual
/// base has no such conversion here.
static std::optional<Pointer> thrownObjectAs(InterpState &S,
                                             const CXXRecordDecl *Base) {
  const auto *RD = QualType(S.ThrownValue->Ty, 0)->getAsCXXRecordDecl();
  Pointer This(S.ThrownValue->B);
  if (RD->getCanonicalDecl() == Base->getCanonicalDecl())
    return This;
  CXXBasePaths Paths(/*FindAmbiguities=*/true, /*RecordPaths=*/true,
                     /*DetectVirtual=*/true);
  if (!RD->isDerivedFrom(Base, Paths) ||
      Paths.isAmbiguous(S.getASTContext().getCanonicalTagType(Base)) ||
      Paths.getDetectedVirtual())
    return std::nullopt;
  return This.atField(S.getContext().collectBaseOffset(Base, RD));
}

/// Calls what() (the member \p Name) on the thrown class object, with the
/// exception set aside and diagnostics off. Returns its string, or nothing if
/// the type has no such member or the call does not produce a readable string.
static std::optional<std::string> callWhat(InterpState &S, CodePtr OpPC,
                                           StringRef Name = "what") {
  const auto *RD = QualType(S.ThrownValue->Ty, 0)->getAsCXXRecordDecl();
  const CXXMethodDecl *What = findWhat(RD, &S.getASTContext().Idents.get(Name));
  if (!What)
    return std::nullopt;
  const Function *Func = S.getContext().getOrCreateFunction(What);
  if (!Func || !Func->hasThisPointer())
    return std::nullopt;

  // The object expression of the call is the thrown object converted to the
  // class that declares what() (a base, e.g. runtime_error::what of a
  // format_error).
  std::optional<Pointer> This = thrownObjectAs(S, What->getParent());
  if (!This)
    return std::nullopt;

  std::optional<std::string> Result;
  callAside(S, OpPC, Func, *This, PT_Ptr,
            [&] { Result = readCString(S.Stk.peek<Pointer>()); });
  return Result;
}

/// std::meta::exception, if \p T is it or a class derived from it.
static const CXXRecordDecl *metaExceptionBase(QualType T) {
  const CXXRecordDecl *RD = T->getAsCXXRecordDecl();
  if (!RD || !RD->hasDefinition())
    return nullptr;
  auto IsMeta = [](const CXXRecordDecl *C) {
    if (!C->getIdentifier() || C->getName() != "exception")
      return false;
    const auto *NS = dyn_cast<NamespaceDecl>(C->getDeclContext());
    if (!NS || !NS->getIdentifier() || NS->getName() != "meta")
      return false;
    const auto *Std = dyn_cast<NamespaceDecl>(NS->getDeclContext());
    return Std && Std->isStdNamespace();
  };
  if (IsMeta(RD))
    return RD->getDefinition();
  const CXXRecordDecl *Found = nullptr;
  RD->forallBases([&](const CXXRecordDecl *B) {
    if (IsMeta(B))
      Found = B;
    return true;
  });
  return Found ? Found->getDefinition() : nullptr;
}

/// The member \p Name of the thrown std::meta::exception (\p Meta its
/// std::meta::exception class), a field of the library (exception.h), and
/// its declaration; a null pointer if there is no such field or the thrown
/// object has no unambiguous non-virtual std::meta::exception base.
static std::pair<Pointer, const FieldDecl *>
metaExceptionField(InterpState &S, const CXXRecordDecl *Meta, StringRef Name) {
  const FieldDecl *Field = nullptr;
  for (const FieldDecl *FD : Meta->fields())
    if (FD->getIdentifier() && FD->getName() == Name)
      Field = FD;
  const Record *R = S.getContext().getRecord(Meta);
  const Record::Field *F = R && Field ? R->getField(Field) : nullptr;
  if (!F)
    return {Pointer(), nullptr};
  std::optional<Pointer> This = thrownObjectAs(S, Meta);
  if (!This)
    return {Pointer(), nullptr};
  Pointer P = This->atField(F->Offset);
  if (!P.isLive() || !P.isInitialized())
    return {Pointer(), nullptr};
  return {P, Field};
}

/// The entity that the thrown std::meta::exception (\p Meta its
/// std::meta::exception class) carries, its from(); null if none.
static const NamedDecl *metaExceptionFrom(InterpState &S,
                                          const CXXRecordDecl *Meta) {
  auto [FromPtr, Field] = metaExceptionField(S, Meta, "__from_");
  if (!Field || !FromPtr.getFieldDesc()->isPrimitive() ||
      FromPtr.getFieldDesc()->getPrimType() != PT_Reflect)
    return nullptr;
  ReflectionValue V = FromPtr.deref<Reflect>().getValue();
  const Decl *D = nullptr;
  switch (V.getKind()) {
  case ReflectionKind::Declaration:
    D = V.castAsDeclaration();
    break;
  case ReflectionKind::Template:
    D = V.castAsTemplate().getAsTemplateDecl();
    break;
  case ReflectionKind::Namespace:
    D = V.castAsNamespace();
    break;
  case ReflectionKind::Parameter:
    D = V.castAsParameter();
    break;
  case ReflectionKind::Type:
    if (const TagDecl *TD = V.castAsType()->getAsTagDecl())
      D = TD;
    else if (const auto *TT = V.castAsType()->getAs<TypedefType>())
      D = TT->getDecl();
    break;
  default:
    break;
  }
  // An entity without a name (the translation unit, a scope()) has no note.
  return dyn_cast_if_present<NamedDecl>(D);
}

/// The place that the thrown std::meta::exception (\p Meta its
/// std::meta::exception class) names by its where(): its
/// std::source_location, read by its line(), column() and file_name(), and
/// the file found by that name, as the preprocessor opened it. Invalid if
/// the library has no where(), or the file is not one this compilation read.
static SourceLocation metaExceptionWhere(InterpState &S, CodePtr OpPC,
                                         const CXXRecordDecl *Meta) {
  auto [Where, Field] = metaExceptionField(S, Meta, "__where_");
  const Pointer WherePtr = Where;
  const CXXRecordDecl *Loc =
      Field ? Field->getType()->getAsCXXRecordDecl() : nullptr;
  if (!Loc || !Loc->hasDefinition())
    return SourceLocation();
  ASTContext &Ctx = S.getASTContext();
  auto Accessor = [&](StringRef Name) -> const Function * {
    for (const NamedDecl *ND :
         Loc->getDefinition()->lookup(&Ctx.Idents.get(Name)))
      if (const auto *MD = dyn_cast<CXXMethodDecl>(ND);
          MD && !MD->isStatic() && MD->getNumParams() == 0)
        if (const Function *F = S.getContext().getOrCreateFunction(MD);
            F && F->hasThisPointer())
          return F;
    return nullptr;
  };
  auto Number = [&](StringRef Name) -> unsigned {
    const Function *F = Accessor(Name);
    OptPrimType T;
    if (F)
      T = S.getContext().classify(F->getDecl()->getReturnType());
    unsigned N = 0;
    if (T && isIntegerType(*T))
      callAside(S, OpPC, F, WherePtr, *T, [&] {
        INT_TYPE_SWITCH(*T, {
          N = static_cast<unsigned>(S.Stk.peek<T>().toAPSInt().getZExtValue());
        });
      });
    return N;
  };
  std::optional<std::string> File;
  if (const Function *F = Accessor("file_name"))
    callAside(S, OpPC, F, WherePtr, PT_Ptr,
              [&] { File = readCString(S.Stk.peek<Pointer>()); });
  unsigned Line = Number("line"), Column = Number("column");
  if (!File || !Line)
    return SourceLocation();
  SourceManager &SM = Ctx.getSourceManager();
  OptionalFileEntryRef FE = SM.getFileManager().getOptionalFileRef(*File);
  if (!FE)
    return SourceLocation();
  return SM.translateFileLineCol(*FE, Line, Column ? Column : 1);
}

/// Whether \p V holds a pointer or a reference: its text names the object it
/// points into by the expression that made it.
static bool holdsPointer(const APValue &V) {
  switch (V.getKind()) {
  case APValue::LValue:
    return true;
  case APValue::Struct:
    for (unsigned I = 0; I != V.getStructNumBases(); ++I)
      if (holdsPointer(V.getStructBase(I)))
        return true;
    for (unsigned I = 0; I != V.getStructNumFields(); ++I)
      if (holdsPointer(V.getStructField(I)))
        return true;
    return false;
  case APValue::Union:
    return V.getUnionField() && holdsPointer(V.getUnionValue());
  case APValue::Array:
    for (unsigned I = 0; I != V.getArrayInitializedElts(); ++I)
      if (holdsPointer(V.getArrayInitializedElt(I)))
        return true;
    return V.hasArrayFiller() && holdsPointer(V.getArrayFiller());
  default:
    return false;
  }
}

bool diagnoseUncaughtException(InterpState &S, CodePtr OpPC) {
  assert(S.ThrownValue);
  QualType UncaughtType = QualType(S.ThrownValue->Ty, 0);
  std::string ValString;
  bool DescribedByWhat = false;

  // A class with a what() is described by it, like std::exception. Only
  // for a note that is shown: a speculative evaluation (isEvaluatable, the
  // constant folding of CodeGen) runs no code for a description.
  if (!S.diagnosing()) {
    // No description.
  } else if (std::optional<std::string> What = callWhat(S, OpPC)) {
    ValString = std::move(*What);
    DescribedByWhat = true;
  } else if (std::optional<std::string> Text;
             isStdString(UncaughtType) && (Text = callWhat(S, OpPC, "c_str"))) {
    // A thrown std::string is described by its text.
    ValString = std::move(*Text);
  } else if (std::optional<std::string> Text;
             S.ThrownValue->T == PT_Ptr && UncaughtType->isPointerType() &&
             UncaughtType->getPointeeType()->isCharType() &&
             (Text = readCString(S.ThrownValue->B->deref<Pointer>()))) {
    // A thrown string (throw "text") is described by its text.
    ValString = std::move(*Text);
  } else if (S.ThrownValue->T) {
    TYPE_SWITCH(*S.ThrownValue->T, {
      ValString =
          S.ThrownValue->B->deref<T>().toDiagnosticString(S.getASTContext());
    });
  } else if (std::optional<APValue> V =
                 Pointer(S.ThrownValue->B)
                     .toRValue(S.getContext(), UncaughtType);
             V && !holdsPointer(*V)) {
    // A class without what(): its value, not the expression that made it
    // (for a native call, one of the plumbing). With a pointer in it (a
    // std::string member) the note names the type only.
    ValString = V->getAsString(S.getASTContext(), UncaughtType);
  }
  // A std::meta::exception: its own note, at the throw, carrying the entity
  // it carries (from()) if any, the place its where() names and whether
  // that place is in the function that threw (the default where()); the
  // required constant evaluation reports it as the error. So is another
  // exception of the library: a class described by its what(), as
  // std::exception and the classes derived from it are, thrown in a system
  // header; it carries no entity or place.
  const SourceManager &SM = S.getASTContext().getSourceManager();
  const CXXRecordDecl *Meta = metaExceptionBase(UncaughtType);
  bool Library =
      Meta || (DescribedByWhat && SM.isInSystemHeader(S.ThrownValue->Loc));
  if (Library && S.diagnosing()) {
    const NamedDecl *From = Meta ? metaExceptionFrom(S, Meta) : nullptr;
    SourceLocation Where =
        Meta ? metaExceptionWhere(S, OpPC, Meta) : SourceLocation();
    bool InThrower = false;
    if (const FunctionDecl *Thrower = S.ThrownValue->Thrower;
        Thrower && Where.isValid())
      InThrower = SM.isPointWithin(SM.getExpansionLoc(Where),
                                   SM.getExpansionLoc(Thrower->getBeginLoc()),
                                   SM.getExpansionLoc(Thrower->getEndLoc()));
    S.FFDiag(S.ThrownValue->Loc, diag::note_ti_uncaught_meta_exception)
        << UncaughtType << ValString << From << Where.getRawEncoding()
        << InThrower;
  } else {
    S.FFDiag(S.ThrownValue->Loc, diag::note_constexpr_uncaught_exception)
        << UncaughtType << ValString.empty() << ValString;
  }
  // Where it was thrown from: the calls that were active at the throw.
  S.addNotes(S.ThrownValue->CallStack);
  return false;
}

} // namespace interp
} // namespace clang
