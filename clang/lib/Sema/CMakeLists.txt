set(LLVM_LINK_COMPONENTS
  Core
  Demangle
  FrontendHLSL
  FrontendOpenMP
  MC
  Object
  Option
  Support
  TargetParser
  )

clang_tablegen(OpenCLBuiltins.inc -gen-clang-opencl-builtins
  SOURCE OpenCLBuiltins.td
  TARGET ClangOpenCLBuiltinsImpl
  )

add_clang_library(clangSema
  AnalysisBasedWarnings.cpp
  CheckExprLifetime.cpp
  CodeCompleteConsumer.cpp
  DeclSpec.cpp
  DelayedDiagnostic.cpp
  DiagnosticCheckpoint.cpp
  HeuristicResolver.cpp
  HLSLBuiltinTypeDeclBuilder.cpp
  HLSLExternalSemaSource.cpp
  IdentifierResolver.cpp
  JumpDiagnostics.cpp
  MultiplexExternalSemaSource.cpp
  NativeBuildCache.cpp
  NativeCallGuard.cpp
  NativeCallState.cpp
  NativeLoad.cpp
  NativeQuiet.cpp
  NativeHelper.cpp
  ParsedAttr.cpp
  Scope.cpp
  ScopeInfo.cpp
  Sema.cpp
  SemaAddedMembers.cpp
  SemaAMDGPU.cpp
  SemaARM.cpp
  SemaAVR.cpp
  SemaAccess.cpp
  SemaAttr.cpp
  SemaAPINotes.cpp
  SemaAvailability.cpp
  SemaBPF.cpp
  SemaBase.cpp
  SemaBoundsSafety.cpp
  SemaCXXScopeSpec.cpp
  SemaCast.cpp
  SemaChecking.cpp
  SemaClassMutation.cpp
  SemaCodeComplete.cpp
  SemaConcept.cpp
  SemaConstevalOnly.cpp
  SemaConsumer.cpp
  SemaCoroutine.cpp
  SemaCUDA.cpp
  SemaDirectX.cpp
  SemaDecl.cpp
  SemaDeclAttr.cpp
  SemaDeclCXX.cpp
  SemaDeclObjC.cpp
  SemaDecorator.cpp
  SemaExceptionSpec.cpp
  SemaExpand.cpp
  SemaExpr.cpp
  SemaExprCXX.cpp
  SemaExprMember.cpp
  SemaExprObjC.cpp
  SemaFixItUtils.cpp
  SemaFunctionEffects.cpp
  SemaHLSL.cpp
  SemaHexagon.cpp
  SemaInit.cpp
  SemaLambda.cpp
  SemaLookup.cpp
  SemaLoongArch.cpp
  SemaMacroCall.cpp
  SemaMetaAccess.cpp
  SemaMetaAnnotations.cpp
  SemaMetaCommon.cpp
  SemaStructuralInterface.cpp
  SemaMetaDefine.cpp
  SemaMetaDiag.cpp
  SemaMetaMembers.cpp
  SemaMetaNames.cpp
  SemaMetaParams.cpp
  SemaMetaPredicates.cpp

  SemaMetaSubstitute.cpp
  SemaMetaTest.cpp
  SemaMetaTokens.cpp
  SemaMetaTypes.cpp
  SemaM68k.cpp
  SemaMIPS.cpp
  SemaMSP430.cpp
  SemaModule.cpp
  SemaNative.cpp
  SemaNativeQuery.cpp
  SemaNVPTX.cpp
  SemaObjC.cpp
  SemaObjCProperty.cpp
  SemaOpenACC.cpp
  SemaOpenACCAtomic.cpp
  SemaOpenACCClause.cpp
  SemaOpenACCClauseAppertainment.cpp
  SemaOpenCL.cpp
  SemaOpenEntity.cpp
  SemaOpenMP.cpp
  SemaOverload.cpp
  SemaPPC.cpp
  SemaPreprocessorMacros.cpp
  SemaProxy.cpp
  SemaPseudoObject.cpp
  SemaRISCV.cpp
  SemaReflect.cpp
  SemaSplice.cpp
  SemaStmt.cpp
  SemaStmtAsm.cpp
  SemaStmtAttr.cpp
  SemaSPIRV.cpp
  SemaSYCL.cpp
  SemaSwift.cpp
  SemaSystemZ.cpp
  SemaBlockExpr.cpp
  SemaReturnVoid.cpp
  SemaTokenInjection.cpp
  SemaTokenSequence.cpp
  SemaTokenInjectionEffects.cpp
  SemaTokenInjectionHandler.cpp
  SemaTokenInjectionTest.cpp
  SemaTemplate.cpp
  SemaTemplateDeduction.cpp
  SemaTemplateDeductionGuide.cpp
  SemaTemplateInstantiate.cpp
  SemaTemplateInstantiateDecl.cpp
  SemaTemplateVariadic.cpp
  SemaType.cpp
  SemaTypeTraits.cpp
  SemaWasm.cpp
  SemaX86.cpp
  TokenInjectionNodeTest.cpp
  TypeLocBuilder.cpp

  DEPENDS
  ClangOpenCLBuiltinsImpl
  acc_gen
  omp_gen
  ClangDriverOptions
  # SemaAMDGPU.cpp includes AMDGPUTargetParser.h, which includes generated
  # TargetParser headers.
  target_parser_gen

  LINK_LIBS
  clangAPINotes
  clangAST
  clangAnalysis
  clangAnalysisLifetimeSafety
  clangBasic
  clangEdit
  clangLex
  clangOptions
  clangSupport
  )

# The in-process native call has a structured exception handler (__try);
# MinGW clang compiles it with Microsoft extensions. Its options differ from
# those of the precompiled header clangSema reuses (clangAST's), which a
# PCH must match: it is compiled without it.
set_source_files_properties(NativeCallGuard.cpp PROPERTIES
  SKIP_PRECOMPILE_HEADERS ON)
if (MINGW AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  set_source_files_properties(NativeCallGuard.cpp PROPERTIES
    COMPILE_OPTIONS "-fms-extensions")
endif()
