//===--- MetaEval.h - Evaluator-independent metafunction core ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The core of the metafunction builtins (__builtin_meta_*), written once for
// both constant evaluators. Each evaluator has one adapter (the classic one in
// ExprConstant.cpp, the bytecode one in ByteCode/InterpBuiltinMeta.cpp) that
//
//   1. evaluates the arguments of the call into MetaArgs (prvalues to their
//      values, glvalues to an LValue APValue designating the object),
//   2. wraps the evaluation in a MetaContext and calls meta::evaluate,
//   3. converts the APValue result back into its own representation.
//
// meta::evaluate asks the groups listed in clang/AST/MetaGroups.def in turn
// (evaluateMeta<Group>, one file Meta<Group>.cpp each).
//
// Calling convention of the builtins (c++26-milestone.md section 5.2):
//   - info, bool, integers, enums: passed and returned directly;
//   - strings and arrays as arguments: (const T *, size_t), read through
//     MetaContext::readElement / readArray / readString;
//   - string results: const char * (or const char8_t *) to a static
//     NUL-terminated string object (makeStaticString);
//   - vector<info> results: iteration primitives (begin/next, count/ith);
//   - class arguments: decomposed into scalars and infos by <meta>;
//   - type-generic builtins: CustomTypeChecking, a dummy 'static_cast<T *>(
//     nullptr)' argument carries T; lvalue arguments arrive as LValues;
//   - errors: only through MetaContext::fail.
//
// This header is append-only: a group adds its shared helpers in its own
// marked section at the end.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_AST_META_METAEVAL_H
#define LLVM_CLANG_LIB_AST_META_METAEVAL_H

#include "clang/AST/APValue.h"
#include "clang/AST/Expr.h"
#include "clang/AST/OptionalDiagnostic.h"
#include "clang/AST/Reflection.h"
#include "clang/AST/TokenInjectionSema.h"
#include "clang/Basic/DiagnosticMeta.h"
#include "clang/Basic/PartialDiagnostic.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SmallVector.h"
#include <optional>
#include <string>

namespace clang {

class ASTContext;
class CallExpr;
class CXXBaseSpecifier;
class CXXRecordDecl;
class Decl;
class Expr;
class FieldDecl;
class FunctionDecl;
class LangOptions;
class MetaSema;
class NamedDecl;
class ParmVarDecl;
class SemaProxy;
class TemplateArgument;
class Token;
class TokenInjectionSema;

namespace interp {
class State;
} // namespace interp

namespace meta {

/// One evaluated argument of a metafunction builtin call.
class MetaArg {
  const Expr *E;
  APValue Value;

public:
  MetaArg(const Expr *E, APValue Value) : E(E), Value(std::move(Value)) {}

  /// The argument expression (for its type and location).
  const Expr *getExpr() const { return E; }
  QualType getType() const;
  bool isGLValue() const;

  /// For a prvalue, its value; for a glvalue, an LValue designating the
  /// object (as the classic evaluator represents pointers).
  const APValue &getValue() const { return Value; }

  bool getBool() const { return Value.getInt().getBoolValue(); }
  const llvm::APSInt &getInt() const { return Value.getInt(); }

  /// The reflection a std::meta::info argument holds.
  ReflectionValue getReflection() const { return Value.getReflection(); }
};

/// Direct: the compiler calls the builtin itself, with no expression
/// evaluated (clang/AST/MetaDirect.h, MetaDirect.cpp).
enum class EvaluatorKind { Classic, Bytecode, Direct };

/// The evaluation a metafunction runs in: the call, the evaluator's state
/// (diagnostics, Sema proxy), and the evaluator-specific services (reading
/// through pointer arguments).
class MetaContext {
  interp::State &S;
  const CallExpr *Call;
  unsigned BuiltinID;
  EvaluatorKind Kind;
  /// Whether fail() records its error as a thrown exception (P3560).
  bool ThrowFailures = false;
  /// The error recorded by fail() when ThrowFailures is set.
  std::optional<PartialDiagnostic> Failure;
  /// Without a call expression: the result type and the location.
  QualType DirectResultType;
  SourceLocation DirectLoc;

protected:
  MetaContext(interp::State &S, const CallExpr *Call, unsigned BuiltinID,
              EvaluatorKind Kind)
      : S(S), Call(Call), BuiltinID(BuiltinID), Kind(Kind) {}
  /// A call with no call expression (EvaluatorKind::Direct): the result
  /// type and the location are given.
  MetaContext(interp::State &S, unsigned BuiltinID, QualType ResultType,
              SourceLocation Loc, EvaluatorKind Kind)
      : S(S), Call(nullptr), BuiltinID(BuiltinID), Kind(Kind),
        DirectResultType(ResultType), DirectLoc(Loc) {}

public:
  virtual ~MetaContext();

  ASTContext &getASTContext() const;
  const LangOptions &getLangOpts() const;
  const CallExpr *getCall() const { return Call; }
  unsigned getBuiltinID() const { return BuiltinID; }
  EvaluatorKind getEvaluatorKind() const { return Kind; }
  /// The name of the builtin, quoted, for diagnostics.
  std::string getBuiltinName() const;
  /// The type of the call (the result type of the metafunction).
  QualType getResultType() const;
  SourceLocation getLoc() const;
  /// The source range of the builtin call (its location when there is no
  /// call expression).
  SourceRange getCallRange() const;

  /// The Sema proxy of this evaluation; null if the evaluation is not
  /// language-mandated (folding, warnings, tooling).
  SemaProxy *getSemaProxy() const;
  /// The Sema services for metafunctions; null if there are none.
  MetaSema *getMetaSema() const;
  /// Like getMetaSema(), but fails the evaluation with "requires semantic
  /// analysis" if there are none.
  MetaSema *requireMetaSema();

  /// The error funnel: every error of a metafunction is reported through
  /// fail(), after which the metafunction returns false. By default the error
  /// is a note explaining why the call is not a constant expression. When the
  /// adapter has called setThrowFailures() (P3560, R10C: the bytecode
  /// interpreter with C++26 exceptions and the thrower of <meta>), fail()
  /// records the first error of the call instead, and the adapter throws it
  /// as a std::meta::exception when the core returns false.
  OptionalDiagnostic fail(unsigned DiagID);
  /// Fails the evaluation with a note even in throw mode: for limits of this
  /// implementation, which are not errors of the program.
  OptionalDiagnostic failHard(unsigned DiagID);
  /// Adds the note \p DiagID at \p Loc to the failure just reported.
  OptionalDiagnostic note(SourceLocation Loc, unsigned DiagID);
  /// failHard(note_meta_not_implemented) << this builtin.
  bool failNotImplemented();
  /// Ends the evaluation at an error the metafunction reported itself
  /// (spec 20: no "not a constant expression" after it), as
  /// std::consteval_error_str does. Returns false.
  virtual bool failReported();
  /// failHard(note_meta_unsupported_by_evaluator) << this builtin.
  bool failUnsupported();
  /// Makes fail() record its error for the adapter to throw.
  void setThrowFailures() { ThrowFailures = true; }

  /// The error fail() recorded in throw mode, or null.
  const PartialDiagnostic *getThrownFailure() const {
    return Failure ? &*Failure : nullptr;
  }
  /// Reports the recorded error as the note fail() gives outside throw mode
  /// (when the adapter cannot throw it).
  void reportThrownFailure();

  /// Reads the element \p Index (relative to the pointer) of the array that
  /// pointer argument \p ArgNo points into, as a prvalue of the pointee type.
  /// Fails the evaluation (with a note) if the element cannot be read.
  /// Evaluates \p E, a constant expression on its own (of kind \p Kind), as
  /// an evaluation nested in this one (G6-NESTED, architecture.md): a
  /// separate evaluation whose failure notes become this one's. Only values
  /// that are constant expression results cross: \p E cannot refer to
  /// objects of this evaluation. Returns false on failure; the caller then
  /// fails without a note of its own. The base implementation is the
  /// classic evaluator's (merged behaviour); the bytecode adapter overrides
  /// it.
  virtual bool evaluateNested(const Expr *E, ConstantExprKind Kind,
                              APValue &Result);

  /// The function that called the function whose body contains this builtin
  /// call (G4: access_context::current() is the scope of its caller), or
  /// null if that function was called by the expression being evaluated
  /// itself (the point of evaluation is then the scope of Sema's current
  /// context). The base implementation returns null.
  virtual const FunctionDecl *getCallingFunction() const;

  /// How this evaluation handles an error of the program that the GCC
  /// implementation reports where it finds it during an evaluation and
  /// recovers from (a stray token in the text of tokenize).
  enum class RecoverableErrorMode {
    /// Report it as an error at the location given and go on.
    Report,
    /// Go on without reporting (the potential-constant check of a constexpr
    /// function).
    Silent,
    /// Fail with a note instead: an evaluation that does not report (a probe
    /// or a speculation; the evaluation the language requires reports it).
    Fail,
  };
  /// The mode for such an error, and in \p Loc where to report it (the call
  /// the program made, out of system headers). The base implementation (the
  /// classic evaluator) fails; the bytecode adapter overrides it.
  virtual RecoverableErrorMode getRecoverableErrorMode(SourceLocation &Loc);

  /// The call of the <meta> function the program called (the outermost of
  /// the <meta> frames around this builtin call), or this builtin call if it
  /// is not called from <meta>: where an effect such as queue_injection takes
  /// place. The base implementation returns the builtin call.
  virtual SourceRange getMetafunctionCallRange() const;
  /// The calls the evaluation is in, innermost first: the call of the
  /// metafunction, then the call of each function of the call stack.
  void getEvaluationCalls(
      SmallVectorImpl<TokenInjectionSema::EvaluationCall> &Calls) const;

  /// Where the expression being evaluated is (recon/spec/behavior.md 3.9,
  /// the point of current_preprocessor_context): the call of the outermost
  /// function it calls, or this builtin call. The base implementation
  /// gives the beginning of getMetafunctionCallRange().
  virtual SourceLocation getEvaluationLoc() const;

  /// The call of the function that called the <meta> function (the call the
  /// program evaluates, for errors of native calls); invalid if unknown. The
  /// base implementation does not know it.
  virtual SourceRange getCallingFunctionCallRange() const { return {}; }

  /// The function that called getCallingFunction() (a native call's
  /// caller, whose scope the native code's access_context::current() is,
  /// 4.4), or null if the expression being evaluated called it. The base
  /// implementation returns null.
  virtual const FunctionDecl *getCallerOfCallingFunction() const {
    return nullptr;
  }

  /// The services through which this evaluation may request token injection
  /// effects (clang/AST/TokenInjectionSema.h), or null if effects are refused
  /// in it (not language-mandated, a check for a potential constant
  /// expression, speculative). The base implementation (the classic
  /// evaluator) refuses them.
  virtual TokenInjectionSema *getEffectsHost() const;

  virtual bool readElement(unsigned ArgNo, uint64_t Index,
                           APValue &Result) = 0;
  /// Writes \p V, a prvalue of the pointee type, to the element \p Index
  /// (relative to the pointer) of the array that pointer argument \p ArgNo
  /// points into (G3: the vector<info> queries write their results into the
  /// vector's buffer). Fails the evaluation (with a note) if the element
  /// cannot be written. The base implementation fails as unsupported; the
  /// bytecode adapter overrides it for std::meta::info elements.
  virtual bool writeElement(unsigned ArgNo, uint64_t Index, const APValue &V);
  /// Reads \p Count elements of pointer argument \p ArgNo.
  bool readArray(unsigned ArgNo, uint64_t Count,
                 SmallVectorImpl<APValue> &Result);
  /// Reads \p Count code units of character-pointer argument \p ArgNo into
  /// \p Result (one byte per code unit: char and char8_t strings).
  virtual bool readString(unsigned ArgNo, uint64_t Count,
                          std::string &Result);

  /// New raw memory (std::meta::raw, recon/spec/behavior.md 17.6) of
  /// \p Bytes bytes, owned by the evaluation like memory from
  /// std::meta::raw::alloc; its address in \p Address. The base
  /// implementation fails as unsupported: only the bytecode interpreter has
  /// raw memory.
  virtual bool allocateRaw(uint64_t Bytes, uint64_t &Address);

  /// Result helpers: an integer or bool of the call's result type.
  APValue makeInt(uint64_t V) const;
  APValue makeInt(const llvm::APSInt &V) const;
  APValue makeBool(bool V) const { return makeInt(V ? 1 : 0); }
  /// A pointer to the first character of a static NUL-terminated string
  /// object holding \p Str, of element type \p CharTy (char or char8_t).
  APValue makeStaticString(StringRef Str, QualType CharTy) const;
};

/// Whether \p BuiltinID is a metafunction builtin handled by this core.
bool isMetaBuiltin(const ASTContext &C, unsigned BuiltinID);

/// Evaluates the metafunction builtin \p BuiltinID on \p Args.
bool evaluate(unsigned BuiltinID, MetaContext &Ctx, ArrayRef<MetaArg> Args,
              APValue &Result);

/// The entry point of each group: sets \p Handled if \p BuiltinID belongs to
/// the group, and then returns whether the evaluation succeeded.
#define META_GROUP(Name)                                                       \
  bool evaluateMeta##Name(unsigned BuiltinID, MetaContext &Ctx,                \
                          ArrayRef<MetaArg> Args, APValue &Result,             \
                          bool &Handled);
#include "clang/AST/MetaGroups.def"

//===----------------------------------------------------------------------===//
// Shared helpers (MetaCommon.cpp). Groups append their sections below.
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// R0: shared helpers, adapted from clang-p2996's ExprConstantMeta.cpp (see
// MetaCommon.cpp for the origin of each).
//===----------------------------------------------------------------------===//

/// \name Templates and template arguments
/// @{

/// The template that the function or variable \p D is a specialization of,
/// or a null TemplateName. Class template specializations are types: use
/// findTemplateOfType.
TemplateName findTemplateOfDecl(const Decl *D);

/// The template that the type \p T names a specialization of (class
/// templates and alias templates), or a null TemplateName.
TemplateName findTemplateOfType(QualType T);

/// Whether \p T, as written, is a specialization of a class or alias
/// template (an alias of a specialization is an alias, not a specialization).
bool isTemplateSpecialization(QualType T);

/// Appends \p Args to \p Out with every pack expanded into its elements.
void expandTemplateArgPacks(ArrayRef<TemplateArgument> Args,
                            SmallVectorImpl<TemplateArgument> &Out);

/// Appends the template arguments of the class or alias template
/// specialization \p T to \p Out (packs expanded). Returns false if \p T is
/// not a template specialization.
bool getTemplateArgumentsFromType(QualType T,
                                  SmallVectorImpl<TemplateArgument> &Out);

/// Appends the template arguments of the function or variable template
/// specialization \p D to \p Out (packs expanded). Returns false if \p D is
/// not a template specialization.
bool getTemplateArgumentsFromDecl(const Decl *D,
                                  SmallVectorImpl<TemplateArgument> &Out);

/// Sets \p Result to the reflection of the template argument \p Arg
/// ([meta.reflection.queries] template_arguments_of): the type (never an
/// alias), the template, the object or function a reference parameter
/// refers to, the template parameter object of a class-type parameter, or
/// the value. \p Arg must not be a pack. Fails the evaluation if the
/// argument cannot be evaluated here.
bool reflectTemplateArgument(MetaContext &Ctx, const TemplateArgument &Arg,
                             ReflectionValue &Result);
/// @}

/// \name Types
/// @{

/// The declaration of the type \p T names: the typedef-name, using-shadow
/// declaration, class or enumeration, or class template specialization.
/// Null if there is none.
NamedDecl *findTypeDecl(QualType T);

/// Removes the sugar of \p T that does not change what it reflects:
/// deduced placeholders and substituted template parameters always; aliases
/// (typedef-names, using-declarations, alias template specializations) if
/// \p UnwrapAliases; references if \p DropRefs; top-level const and volatile
/// if \p DropCV. Elaborations (keywords, qualifiers) of class and
/// enumeration types are removed as well.
QualType desugarType(QualType T, bool UnwrapAliases, bool DropCV,
                     bool DropRefs);

/// The type alias that \p Written, a declaration's written type, is as a
/// whole (typedef or using, also named through a using-declaration), or a
/// null type: a qualified or otherwise composed type is not an alias
/// (declared_type_of, spec 16e).
QualType writtenAlias(QualType Written);

/// Whether the function type \p T has a non-throwing exception
/// specification (noexcept or noexcept(true)).
bool isFunctionOrMethodNoexcept(QualType T);
/// Whether \p T is const-qualified, or is the type of a const member
/// function.
bool isConstQualifiedType(QualType T);
/// Whether \p T is volatile-qualified, or is the type of a volatile member
/// function.
bool isVolatileQualifiedType(QualType T);
/// @}

/// \name Names
/// @{

/// The name of the template \p TName, unqualified.
std::string getTemplateName(const ASTContext &C, TemplateName TName);

/// The name of the declaration \p D, unqualified; for a function or variable
/// template specialization, the name of its template. Empty for an unnamed
/// declaration and for template parameter objects.
std::string getDeclName(const ASTContext &C, const Decl *D);

/// Sets \p Out to the name of the function parameter \p PVD as its
/// declarations agree on it ([meta.reflection.names] identifier_of): the
/// name given by every declaration that names it, or empty if none does.
/// Returns false if two declarations give different names. A parameter
/// expanded from a function parameter pack has no name.
bool getParameterName(const ParmVarDecl *PVD, std::string &Out);

/// The parameter of the most recent declaration of \p PVD's function that
/// corresponds to \p PVD.
const ParmVarDecl *getMostRecentParmVarDecl(const ParmVarDecl *PVD);
/// @}

/// \name Declarations and members
/// @{

/// Whether \p D is a declaration that member iteration (members_of) visits:
/// the first declaration of an entity in its lexical scope that is a
/// variable, function (with satisfied constraints and a deduced return
/// type), type, non-static data member, template, namespace or namespace
/// alias, and not a block-scope extern declaration, injected-class-name,
/// closure type or template specialization.
bool isReflectableDecl(MetaSema &Sema, Decl *D);

/// has-type(r) ([meta.reflection.queries]) for a reflection of the
/// declaration \p VD: false for constructors, destructors, structured
/// bindings and entities whose type contains an undeduced placeholder type.
/// The one predicate of every query that needs the type of a declaration
/// (type_of, return_type_of).
bool declarationHasType(MetaContext &Ctx, const ValueDecl *VD);

/// The placeholder type \p T is, cv ignored (auto, decltype(auto), a
/// constrained auto, a deduced class type not deduced yet); null if \p T is
/// none (also auto& and auto*, a reference and a pointer to one).
const DeducedType *getPlaceholderType(QualType T);

/// The first declaration, starting at \p D (if \p Inclusive) or after it,
/// that member iteration visits in \p D's semantic context, or null at the
/// end. Descends into linkage specifications and walks the blocks of a
/// namespace. Declarations whose lexical context differs from their
/// semantic context (members defined out of line) are not visited.
Decl *findIterableMember(MetaSema &Sema, Decl *D, bool Inclusive);

/// Sets \p Result to the reflection of the parent of the declaration \p D
/// (the closest enclosing namespace, class, enumeration or function). Fails
/// the evaluation if \p D is null (\p R has no declaration) or has C
/// language linkage. \p R is the reflection being queried, for diagnostics.
bool parentOf(MetaContext &Ctx, ReflectionValue R, const Decl *D,
              ReflectionValue &Result);

/// Whether \p FD is a special member function (a default, copy or move
/// constructor, a copy or move assignment operator, or a destructor).
bool isSpecialMember(const FunctionDecl *FD);
/// @}

/// \name Layout
/// @{

/// The offset in bits of the non-static data member \p FD in its class.
uint64_t getBitOffsetOfField(const ASTContext &C, const FieldDecl *FD);
/// The offset of the base class subobject \p Base (a base-specifier of
/// \p Derived) in \p Derived.
CharUnits getOffsetOfBase(const ASTContext &C, const CXXRecordDecl *Derived,
                          const CXXBaseSpecifier *Base);
/// @}

/// \name Diagnostics
/// @{

/// A description of what \p R reflects for diagnostics ("a type", "a
/// non-static data member", "the global namespace", ...).
StringRef describeReflection(ReflectionValue R);

/// Fails the evaluation with "expected a reflection of \p Expected, but got
/// <describeReflection(Got)>"; returns false.
bool failExpectedReflection(MetaContext &Ctx, StringRef Expected,
                            ReflectionValue Got);
/// Fails the evaluation with "expected a reflection of \p Expected"; returns
/// false.
bool failExpectedReflection(MetaContext &Ctx, StringRef Expected);

/// R10C: what() of the std::meta::exception thrown for the error \p Failure
/// of the metafunction \p Metafunction (the <meta> function the program
/// called; null if the builtin was called from elsewhere): the GCC fork's
/// text where it has one (what() is observable program behaviour, so it
/// matches the behavioural reference), else nothing (the caller uses the text
/// of the note). One table (MetaCommon.cpp).
std::optional<StringRef> getMetaExceptionText(const FunctionDecl *Metafunction,
                                              const PartialDiagnostic &Failure);
/// @}

//===----------------------------------------------------------------------===//
// G3: members, scopes and templates (MetaMembers.cpp)
//===----------------------------------------------------------------------===//

/// The queries of __builtin_meta_members_gather. The values are a contract
/// with <meta> (clang/lib/Headers/cxx/__meta/members.h): append only.
enum class MemberQuery : unsigned {
  Members = 0,              ///< members_of
  Bases = 1,                ///< bases_of
  StaticDataMembers = 2,    ///< static_data_members_of
  NonstaticDataMembers = 3, ///< nonstatic_data_members_of
  Subobjects = 4,           ///< subobjects_of: bases, then non-static data
                            ///< members
  Enumerators = 5,          ///< enumerators_of (no access context)
  TemplateArguments = 6,    ///< template_arguments_of (no access context)
  Parameters = 7,           ///< parameters_of (R8, MetaParams.cpp; no access
                            ///< context)
  Annotations = 8,          ///< annotations_of (R7, MetaAnnotations.cpp); the
                            ///< scope argument is the type of
                            ///< annotations_of_with_type (null: all)
  Last = Annotations
};

/// Appends to \p Out the reflections that query \p Q yields for \p R in the
/// access context (\p Scope, \p Designating): members and bases that are not
/// accessible there are left out. A null \p Scope is the unchecked context
/// (access_context::unchecked()), in which nothing is left out. Fails the
/// evaluation if \p R does not satisfy the query's precondition. The member
/// queries need the Sema services (the evaluation fails without them).
bool gatherMembers(MetaContext &Ctx, ReflectionValue R, MemberQuery Q,
                   ReflectionValue Scope, ReflectionValue Designating,
                   SmallVectorImpl<ReflectionValue> &Out);

//===----------------------------------------------------------------------===//
// G3 -> G4: access checking of the member queries (MetaAccess.cpp)
//===----------------------------------------------------------------------===//

/// Sets \p Accessible to whether \p R, a reflection of a class member or of
/// a direct base class relationship, is accessible in the access context
/// (\p Scope, \p Designating) ([meta.reflection.access.queries]
/// is_accessible). \p Scope is not the null reflection (unchecked contexts
/// are not checked). Returns false after failing the evaluation.
bool isAccessibleIn(MetaContext &Ctx, ReflectionValue R, ReflectionValue Scope,
                    ReflectionValue Designating, bool &Accessible);

/// Sets \p Scope to the scope of access_context::current() called by the
/// function whose body contains this builtin call: the closest function,
/// class or namespace around the caller (MetaContext::getCallingFunction), or
/// around Sema's current context if there is none; a consteval block is not a
/// scope of its own. Returns false after failing the evaluation.
bool getCurrentAccessScope(MetaContext &Ctx, ReflectionValue &Scope);

//===----------------------------------------------------------------------===//
// G6: substitute, extract and reflect_constant (MetaSubstitute.cpp), also for
// other groups (the substitute-based type traits of G5)
//===----------------------------------------------------------------------===//

/// [meta.reflection.substitute] substitute(Templ, Args): sets \p Result to
/// the reflection of Templ<Args...>: the type of a class or alias template
/// specialization (not instantiated), the function or variable template
/// specialization, or the bool value of a concept-id. Fails the evaluation if
/// \p Templ is not a template, an argument cannot be a template argument, or
/// Templ<Args...> is not a valid template-id (checked as in SFINAE).
bool substituteTemplate(MetaContext &Ctx, ReflectionValue Templ,
                        ArrayRef<ReflectionValue> Args,
                        ReflectionValue &Result);

/// can_substitute(Templ, Args): sets \p Result to whether Templ<Args...> is a
/// valid template-id. Fails the evaluation if \p Templ is not a template or
/// an argument cannot be a template argument.
bool canSubstituteTemplate(MetaContext &Ctx, ReflectionValue Templ,
                           ArrayRef<ReflectionValue> Args, bool &Result);

/// [meta.reflection.extract] extract<T>(R) for a type \p T that is neither a
/// reference nor a class type: sets \p Result to the value of the value,
/// object, variable or enumerator \p R represents, or to the pointer (to
/// member) to the function or non-static member it represents. Objects and
/// variables are read by an evaluation nested in this one.
bool extractValue(MetaContext &Ctx, QualType T, ReflectionValue R,
                  APValue &Result);

/// [meta.reflection.result] reflect_constant(V) for the value \p V of type
/// \p T: a reflection of the value, or of the template parameter object for a
/// class type. Fails the evaluation if \p T is not structural or \p V cannot
/// be the value of a constant template argument.
bool reflectConstant(MetaContext &Ctx, QualType T, const APValue &V,
                     ReflectionValue &Result);

/// [meta.reflection.extract] constant_of(R): the reflection of the value of
/// what \p R represents (a value or a template parameter object), \p R itself
/// for a function.
bool constantOf(MetaContext &Ctx, ReflectionValue R, ReflectionValue &Result);

/// [meta.define.static] reflect_constant_array (R5, MetaDefine.cpp): the
/// reflection of the template parameter object of type const T[n] whose
/// elements are the values that \p Elems (reflect_constant results of type
/// \p T) represent. Fails the evaluation for an empty \p Elems (the library
/// makes the std::array<T, 0> object).
bool reflectConstantArray(MetaContext &Ctx, QualType T,
                          ArrayRef<ReflectionValue> Elems,
                          ReflectionValue &Result);

//===----------------------------------------------------------------------===//
// R8: function parameters (MetaParams.cpp)
//===----------------------------------------------------------------------===//

/// Appends to \p Out what parameters_of(\p R) yields
/// ([meta.reflection.queries]): the parameters of the function \p R
/// reflects (those of its first declaration, so that the reflection of a
/// parameter does not depend on the declaration it came from), or the types
/// in the parameter-type-list of the function type \p R reflects. Fails the
/// evaluation if \p R is neither.
bool gatherParameters(MetaContext &Ctx, ReflectionValue R,
                      SmallVectorImpl<ReflectionValue> &Out);

//===----------------------------------------------------------------------===//
// R7: annotations (MetaAnnotations.cpp)
//===----------------------------------------------------------------------===//

/// Appends to \p Out what annotations_of(\p R) yields
/// ([meta.reflection.annotation]): the annotations of every declaration of
/// the entity \p R represents (for a function parameter, of its declaration
/// in every declaration of its function), in the order of their declarations.
/// If \p Type is not null, annotations_of_with_type(\p R, \p Type): only the
/// annotations whose type is that type, cv ignored. Fails the evaluation if
/// \p R is not a type, type alias, variable, function, function parameter,
/// namespace, enumerator, direct base class relationship or non-static data
/// member, or \p Type is not a complete type.
bool gatherAnnotations(MetaContext &Ctx, ReflectionValue R,
                       ReflectionValue Type,
                       SmallVectorImpl<ReflectionValue> &Out);

/// Sets \p Result to constant_of(\p R) for the annotation \p R: the
/// reflection of its underlying constant, as reflect_constant gives it (a
/// value, or a template parameter object). type_of and extract of an
/// annotation are those of this reflection.
bool annotationConstant(MetaContext &Ctx, ReflectionValue R,
                        ReflectionValue &Result);

//===----------------------------------------------------------------------===//
// Native compile-time code (MetaNative.cpp)
//===----------------------------------------------------------------------===//

/// Evaluates __builtin_ti_native (routed from the TokenInjection group).
bool evaluateNative(MetaContext &Ctx, ArrayRef<MetaArg> Args, APValue &Result);
bool evaluateNativeType(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                        APValue &Result);

//===----------------------------------------------------------------------===//
// Modules, recon/spec/behavior.md 5.2-5.4 (MetaModules.cpp)
//===----------------------------------------------------------------------===//

/// Evaluate __builtin_ti_preprocessor, __builtin_ti_preprocessor_query and
/// __builtin_ti_preprocessor_text (MetaPreprocessor.cpp).
bool evaluatePreprocessor(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                          APValue &Result);
bool evaluatePreprocessorQuery(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                               APValue &Result);
bool evaluatePreprocessorText(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                              APValue &Result);

/// Evaluates __builtin_ti_module (routed from the TokenInjection group).
bool evaluateModule(MetaContext &Ctx, ArrayRef<MetaArg> Args, APValue &Result);
/// Evaluates __builtin_ti_module_query.
bool evaluateModuleQuery(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                         APValue &Result);

//===----------------------------------------------------------------------===//
// T7: token reflections (MetaTokenReflections.cpp)
//===----------------------------------------------------------------------===//

/// Evaluates __builtin_ti_token_reflection or
/// __builtin_ti_token_reflection_query (routed from the TokenInjection group).
bool evaluateTokenReflection(unsigned BuiltinID, MetaContext &Ctx,
                             ArrayRef<MetaArg> Args, APValue &Result);

//===----------------------------------------------------------------------===//
// T1: lexing text into tokens (MetaTokens.cpp)
//===----------------------------------------------------------------------===//

/// Lexes \p Text as tokenize does (no preprocessing, a buffer of its own
/// named \p BufferName included at this builtin call) into \p Out. A stray
/// token is reported at the call and dropped, or fails the evaluation in an
/// evaluation that does not report. False after such a failure.
bool lexTextAtCall(MetaContext &Ctx, StringRef Text, StringRef BufferName,
                   SmallVectorImpl<Token> &Out);

/// Whether the metafunction builtin \p BuiltinID reports its errors as a
/// thrown std::meta::exception (P3560): the reflection metafunctions, the
/// token reflection queries. The bytecode compiler emits the catch epilog
/// after a call of each of them.
bool throwsMetaException(const ASTContext &C, unsigned BuiltinID);

} // namespace meta
} // namespace clang

#endif // LLVM_CLANG_LIB_AST_META_METAEVAL_H
