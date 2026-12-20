//===--- SemaMetaDefine.cpp - Sema for metafunctions: Define --------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Sema for the data member description, define_aggregate and P3491
// metafunction builtins: the checks of their calls and the MetaSemaImpl
// service defineAggregate.
//
// MetaSemaImpl::defineAggregate is adapted from brevzin/llvm-project, branch
// compiler-explorer/barry, commit 954c3dae (clang/lib/Sema/SemaReflect.cpp:
// 700-920 DefineAggregate), Barry Revzin's adaptation to LLVM trunk of
// bloomberg/clang-p2996, branch p2996, commit 562409c7942
// (clang/lib/Sema/SemaReflect.cpp:606-868). Changes: unnamed members stay
// unnamed (they are bit-fields; the fork names them "__N"); the injection rule
// is checked by the core before the class is defined; non-type template
// arguments of a specialization other than integers become expressions holding
// their value; an unsupported template argument fails instead of aborting; the
// definition is journalled when token injection is on.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/Reflection.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticMeta.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/EffectJournal.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/ParsedAttr.h"
#include "clang/Sema/ParsedTemplate.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaReflection.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "llvm/Support/SaveAndRestore.h"

using namespace clang;

//===----------------------------------------------------------------------===//
// Checks of the calls
//===----------------------------------------------------------------------===//

/// Converts argument \p I of \p TheCall to \p Ty as for a parameter.
static bool convertArg(Sema &S, CallExpr *TheCall, unsigned I, QualType Ty) {
  ExprResult R = S.PerformCopyInitialization(
      InitializedEntity::InitializeParameter(S.Context, Ty, false),
      TheCall->getArg(I)->getExprLoc(), TheCall->getArg(I));
  if (R.isInvalid())
    return true;
  TheCall->setArg(I, R.get());
  return false;
}

/// Converts argument \p I of \p TheCall to a pointer to a character type
/// (char or char8_t only if \p NarrowOnly).
static bool convertCharPointerArg(Sema &S, unsigned BuiltinID,
                                  CallExpr *TheCall, unsigned I,
                                  bool NarrowOnly) {
  ExprResult R = S.DefaultFunctionArrayLvalueConversion(TheCall->getArg(I));
  if (R.isInvalid())
    return true;
  QualType PT = R.get()->getType();
  QualType CharTy = PT->isPointerType()
                        ? PT->getPointeeType().getUnqualifiedType()
                        : QualType();
  bool Ok = !CharTy.isNull() &&
            (NarrowOnly ? (CharTy->isSpecificBuiltinType(BuiltinType::Char_S) ||
                           CharTy->isSpecificBuiltinType(BuiltinType::Char_U) ||
                           CharTy->isChar8Type())
                        : CharTy->isAnyCharacterType());
  if (!Ok)
    return S.Diag(R.get()->getExprLoc(),
                  diag::err_meta_builtin_requires_pointer_argument)
           << (I + 1) << S.Context.BuiltinInfo.getQuotedName(BuiltinID) << PT;
  TheCall->setArg(I, R.get());
  return false;
}

CXX26AnnotationAttr *
SemaReflection::BuildAnnotationOfConstant(ReflectionValue A,
                                          SourceLocation Loc) {
  ASTContext &C = getASTContext();
  const ReflectedConstant *K = A.castAsConstant();
  QualType T = K->getType().getUnqualifiedType();
  const APValue *V = &K->getValue();
  if (A.isObject()) {
    const auto *TPO = dyn_cast_if_present<TemplateParamObjectDecl>(
        V->getLValueBase().dyn_cast<const ValueDecl *>());
    if (!TPO)
      return nullptr;
    T = TPO->getType().getUnqualifiedType();
    V = &TPO->getValue();
  }
  auto *OVE = new (C) OpaqueValueExpr(Loc, T, VK_PRValue);
  Expr *E = ConstantExpr::Create(C, OVE, *V);
  return CXX26AnnotationAttr::CreateImplicit(C, E, SourceRange(Loc));
}

/// data_member_spec(info type, const CharT *name, size_t name_len,
/// bool has_name, bool has_alignment, int alignment, bool has_width,
/// int width, bool no_unique_address, const info *annotations,
/// size_t n_annotations), CharT char or char8_t.
static bool checkDataMemberSpec(Sema &S, unsigned BuiltinID,
                                CallExpr *TheCall) {
  if (S.checkArgCount(TheCall, 11))
    return true;
  ASTContext &C = S.Context;
  if (convertArg(S, TheCall, 0, C.MetaInfoTy) ||
      convertCharPointerArg(S, BuiltinID, TheCall, 1, /*NarrowOnly=*/true) ||
      convertArg(S, TheCall, 2, C.getSizeType()))
    return true;
  const QualType Rest[] = {C.BoolTy, C.BoolTy, C.IntTy,
                           C.BoolTy, C.IntTy,  C.BoolTy};
  for (unsigned I = 0; I != 6; ++I)
    if (convertArg(S, TheCall, 3 + I, Rest[I]))
      return true;
  return convertArg(S, TheCall, 9,
                    C.getPointerType(C.MetaInfoTy.withConst())) ||
         convertArg(S, TheCall, 10, C.getSizeType());
}

/// is_string_literal(const CharT *p), CharT a character type.
static bool checkIsStringLiteral(Sema &S, unsigned BuiltinID,
                                 CallExpr *TheCall) {
  if (S.checkArgCount(TheCall, 1))
    return true;
  return convertCharPointerArg(S, BuiltinID, TheCall, 0, /*NarrowOnly=*/false);
}

/// reflect_constant_array_of(info T, const T *p, size_t n,
/// bool zero_terminated), T an arithmetic or enumeration type.
static bool checkReflectConstantArrayOf(Sema &S, unsigned BuiltinID,
                                        CallExpr *TheCall) {
  if (S.checkArgCount(TheCall, 4))
    return true;
  ASTContext &C = S.Context;
  if (convertArg(S, TheCall, 0, C.MetaInfoTy))
    return true;
  ExprResult R = S.DefaultFunctionArrayLvalueConversion(TheCall->getArg(1));
  if (R.isInvalid())
    return true;
  QualType PT = R.get()->getType();
  QualType ElemTy = PT->isPointerType() ? PT->getPointeeType() : QualType();
  if (ElemTy.isNull() ||
      !(ElemTy->isArithmeticType() || ElemTy->isEnumeralType()))
    return S.Diag(R.get()->getExprLoc(),
                  diag::err_meta_builtin_requires_pointer_argument)
           << 2 << C.BuiltinInfo.getQuotedName(BuiltinID) << PT;
  TheCall->setArg(1, R.get());
  return convertArg(S, TheCall, 2, C.getSizeType()) ||
         convertArg(S, TheCall, 3, C.BoolTy);
}

bool clang::checkMetaDefineCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                                bool &Handled) {
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_reflect_constant_array_of:
    Handled = true;
    return checkReflectConstantArrayOf(S, BuiltinID, TheCall);
  case Builtin::BI__builtin_meta_data_member_spec:
    Handled = true;
    return checkDataMemberSpec(S, BuiltinID, TheCall);
  case Builtin::BI__builtin_meta_is_string_literal:
    Handled = true;
    return checkIsStringLiteral(S, BuiltinID, TheCall);
  default:
    return false;
  }
}

//===----------------------------------------------------------------------===//
// defineAggregate
//===----------------------------------------------------------------------===//

namespace {
/// The journal entry of a class defined by define_aggregate. A definition is
/// only ever undone when the evaluation of its consteval block fails, which
/// makes the program ill-formed (a consteval block is never evaluated
/// speculatively), and a complete class cannot become incomplete again in
/// Clang (its layout and the consumer may have seen it). So the undo marks
/// the definition invalid, which keeps the errors that follow quiet.
class DefineAggregateEntry final : public sema::JournalEntry {
  CXXRecordDecl *Definition;

public:
  explicit DefineAggregateEntry(CXXRecordDecl *Definition)
      : Definition(Definition) {}
  void undo(Sema &) override { Definition->setInvalidDecl(); }
};
} // namespace

/// A parsed template argument for the converted template argument \p TArg of
/// the class template specialization being defined, or false if there is
/// none.
static bool
makeParsedTemplateArgument(Sema &S, const TemplateArgument &TArg,
                           SourceLocation Loc,
                           SmallVectorImpl<ParsedTemplateArgument> &Out) {
  ASTContext &C = S.Context;
  auto ValueArg = [&](QualType T, const APValue &V) {
    Expr *E = new (C) OpaqueValueExpr(Loc, T, VK_PRValue);
    E = ConstantExpr::Create(C, E, V);
    Out.emplace_back(ParsedTemplateArgument::NonType, E, Loc);
  };
  switch (TArg.getKind()) {
  case TemplateArgument::Type:
    Out.emplace_back(ParsedTemplateArgument::Type,
                     TArg.getAsType().getAsOpaquePtr(), Loc);
    return true;
  case TemplateArgument::Integral:
    Out.emplace_back(ParsedTemplateArgument::NonType,
                     IntegerLiteral::Create(C, TArg.getAsIntegral(),
                                            TArg.getIntegralType(), Loc),
                     Loc);
    return true;
  case TemplateArgument::Template: {
    CXXScopeSpec SS;
    Out.emplace_back(SourceLocation(), SS,
                     ParsedTemplateTy::make(TArg.getAsTemplate()), Loc);
    return true;
  }
  case TemplateArgument::Declaration: {
    // An object or function bound to a reference parameter, or whose address
    // is the value of a pointer parameter.
    ValueDecl *D = TArg.getAsDecl();
    QualType ParamTy = TArg.getParamTypeForDecl();
    Expr *E = S.BuildDeclRefExpr(D, D->getType().getNonReferenceType(),
                                 VK_LValue, Loc);
    if (!ParamTy->isReferenceType()) {
      ExprResult Addr = S.CreateBuiltinUnaryOp(Loc, UO_AddrOf, E);
      if (Addr.isInvalid())
        return false;
      E = Addr.get();
    }
    Out.emplace_back(ParsedTemplateArgument::NonType, E, Loc);
    return true;
  }
  case TemplateArgument::NullPtr:
    ValueArg(TArg.getNullPtrType(),
             APValue(static_cast<const ValueDecl *>(nullptr), CharUnits::Zero(),
                     APValue::NoLValuePath(), /*IsNullPtr=*/true));
    return true;
  case TemplateArgument::StructuralValue:
    ValueArg(TArg.getStructuralValueType(), TArg.getAsStructuralValue());
    return true;
  default:
    return false;
  }
}

/// The type specifier of the class key of \p RD.
static unsigned classKeySpec(const CXXRecordDecl *RD) {
  if (RD->getTagKind() == TagTypeKind::Class)
    return TST_class;
  if (RD->getTagKind() == TagTypeKind::Union)
    return TST_union;
  return TST_struct;
}

/// Declares the explicit specialization \p CTSD of its template, to be
/// defined in \p ClsScope.
static DeclResult declareSpecialization(Sema &S, Scope &ClsScope,
                                        ClassTemplateSpecializationDecl *CTSD,
                                        unsigned TypeSpec,
                                        SourceLocation DefinitionLoc) {
  TemplateName TName(CTSD->getSpecializedTemplate());
  ParsedTemplateTy ParsedTemplate = ParsedTemplateTy::make(TName);

  SmallVector<ParsedTemplateArgument, 4> ParsedTArgs;
  for (const TemplateArgument &Arg : CTSD->getTemplateArgs().asArray()) {
    ArrayRef<TemplateArgument> Elems(Arg);
    if (Arg.getKind() == TemplateArgument::Pack)
      Elems = Arg.getPackAsArray();
    for (const TemplateArgument &TA : Elems)
      if (!makeParsedTemplateArgument(S, TA, DefinitionLoc, ParsedTArgs))
        return DeclResult(/*Invalid=*/true);
  }

  SmallVector<TemplateIdAnnotation *, 1> CleanupList;
  TemplateIdAnnotation *TAnnot = TemplateIdAnnotation::Create(
      SourceLocation{}, SourceLocation{}, CTSD->getIdentifier(), OO_None,
      ParsedTemplate, TNK_Type_template, SourceLocation{}, SourceLocation{},
      ParsedTArgs, false, CleanupList);

  SmallVector<TemplateParameterList *, 1> MTP;
  MTP.push_back(S.ActOnTemplateParameterList(0, SourceLocation{},
                                             SourceLocation{}, SourceLocation{},
                                             {}, SourceLocation{}, nullptr));

  CXXScopeSpec SS;
  DeclResult R = S.ActOnClassTemplateSpecialization(
      &ClsScope, TypeSpec, TagUseKind::Definition, DefinitionLoc,
      SourceLocation{}, SS, *TAnnot, ParsedAttributesView::none(), MTP,
      nullptr);
  for (auto *TA : CleanupList)
    TA->Destroy();
  return R;
}

/// Redeclares the class \p IncompleteDecl, to be defined. The tag
/// declaration to be completed is injected into the current scope, so that
/// ActOnTag finds it and the new declaration redeclares it.
static DeclResult redeclareClass(Sema &S, CXXRecordDecl *IncompleteDecl,
                                 unsigned TypeSpec,
                                 SourceLocation DefinitionLoc) {
  Scope *Sc = S.getCurScope();
  for (; Sc; Sc = Sc->getParent())
    if (Sc->isDeclScope(IncompleteDecl))
      break;
  if (!Sc)
    Sc = S.getCurScope();
  S.IdResolver.AddDecl(IncompleteDecl);
  Sc->AddDecl(IncompleteDecl);

  CXXScopeSpec SS;
  TypeResult TR;
  bool OwnedDecl = true, IsDependent = false;
  MultiTemplateParamsArg MTP;
  DeclResult R =
      S.ActOnTag(Sc, TypeSpec, TagUseKind::Definition, DefinitionLoc, SS,
                 IncompleteDecl->getIdentifier(), IncompleteDecl->getBeginLoc(),
                 ParsedAttributesView::none(), AS_none, SourceLocation{}, MTP,
                 OwnedDecl, IsDependent, SourceLocation{}, false, TR, false,
                 false, OffsetOfKind::Outside, nullptr);
  assert((R.isInvalid() || declaresSameEntity(IncompleteDecl, R.get())) &&
         "the new tag should declare the class being completed");
  return R;
}

/// Declares the data member \p Info in the class being defined in
/// \p ClsScope: its type, name, bit-field width, alignas,
/// [[no_unique_address]] and annotations.
static void declareDataMember(Sema &S, Scope &ClsScope,
                              const DataMemberSpecInfo &Info,
                              SourceLocation DefinitionLoc,
                              AttributeFactory &AttrFactory,
                              AttributePool &AttrPool) {
  unsigned DiagID;
  const char *PrevSpec;
  DeclSpec DS(AttrFactory);
  DS.SetStorageClassSpec(S, DeclSpec::SCS_unspecified, DefinitionLoc, PrevSpec,
                         DiagID, S.Context.getPrintingPolicy());
  DS.SetTypeSpecType(TST_typename, DefinitionLoc, PrevSpec, DiagID,
                     ParsedType::make(Info.Type),
                     S.Context.getPrintingPolicy());

  ParsedAttributesView MemberAttrs;
  SourceRange Range(DefinitionLoc, DefinitionLoc);
  if (Info.Alignment) {
    IdentifierInfo &II = S.Context.Idents.get("alignas");
    Expr *IL = IntegerLiteral::Create(
        S.Context, llvm::APSInt::getUnsigned(*Info.Alignment),
        S.Context.getSizeType(), DefinitionLoc);
    ArgsUnion Args(IL);
    MemberAttrs.addAtEnd(AttrPool.create(&II, Range, {}, &Args, 1,
                                         ParsedAttr::Form(tok::kw_alignas)));
  }
  if (Info.NoUniqueAddress) {
    IdentifierInfo &II = S.Context.Idents.get("no_unique_address");
    MemberAttrs.addAtEnd(
        AttrPool.create(&II, Range, {}, nullptr, 0, ParsedAttr::Form::CXX11()));
  }

  Declarator MemberDeclarator(DS, MemberAttrs, DeclaratorContext::Member);
  if (Info.Name)
    MemberDeclarator.SetIdentifier(const_cast<IdentifierInfo *>(Info.Name),
                                   DefinitionLoc);
  Expr *BitWidthE = nullptr;
  if (Info.BitWidth)
    BitWidthE = IntegerLiteral::Create(
        S.Context, llvm::APSInt::getUnsigned(*Info.BitWidth),
        S.Context.getSizeType(), DefinitionLoc);

  VirtSpecifiers VS;
  MultiTemplateParamsArg MTP;
  Decl *Member = S.ActOnCXXMemberDeclarator(
      &ClsScope, AS_public, MemberDeclarator, MTP, BitWidthE, VS, ICIS_NoInit);
  if (Member)
    for (ReflectionValue A : Info.Annotations)
      if (CXX26AnnotationAttr *Attr =
              S.Reflection().BuildAnnotationOfConstant(A, DefinitionLoc))
        Member->addAttr(Attr);
}

CXXRecordDecl *MetaSemaImpl::defineAggregate(
    CXXRecordDecl *IncompleteDecl,
    ArrayRef<const ReflectedDataMemberSpec *> MemberSpecs, Decl *ContainingDecl,
    SourceLocation DefinitionLoc) {
  llvm::SaveAndRestore RestoreDC(S.CurContext,
                                 IncompleteDecl->getDeclContext());
  Scope ClsScope(S.getCurScope(), Scope::ClassScope | Scope::DeclScope,
                 S.Diags);
  ClsScope.setEntity(IncompleteDecl->getDeclContext());

  unsigned TypeSpec = classKeySpec(IncompleteDecl);
  auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(IncompleteDecl);
  DeclResult NewDeclResult =
      CTSD ? declareSpecialization(S, ClsScope, CTSD, TypeSpec, DefinitionLoc)
           : redeclareClass(S, IncompleteDecl, TypeSpec, DefinitionLoc);
  if (NewDeclResult.isInvalid())
    return nullptr;
  auto *NewDecl = cast<CXXRecordDecl>(NewDeclResult.get());

  // Start the new definition.
  S.ActOnTagStartDefinition(&ClsScope, NewDecl);
  S.ActOnStartCXXMemberDeclarations(&ClsScope, NewDecl, SourceLocation{}, false,
                                    false, SourceLocation{});
  AttributeFactory AttrFactory;
  AttributePool AttrPool(AttrFactory);
  for (const ReflectedDataMemberSpec *Spec : MemberSpecs)
    declareDataMember(S, ClsScope, Spec->getInfo(), DefinitionLoc, AttrFactory,
                      AttrPool);

  // Finish the member-specification and the class definition.
  S.ActOnFinishCXXMemberSpecification(
      &ClsScope, NewDecl->getBeginLoc(), NewDecl, SourceLocation{},
      SourceLocation{}, ParsedAttributesView::none());
  S.ActOnTagFinishDefinition(&ClsScope, NewDecl, DefinitionLoc);
  S.ActOnPopScope(DefinitionLoc, &ClsScope);

  // A failed evaluation of the consteval block undoes the definition.
  if (S.getLangOpts().TokenInjection) {
    sema::EffectJournal &J = S.TokenInjection().getEffectJournal();
    if (J.hasOpenFrame())
      J.record(std::make_unique<DefineAggregateEntry>(NewDecl));
  }
  return NewDecl;
}
