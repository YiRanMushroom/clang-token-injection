//===- OptionUtils.h - Utilities for command line arguments -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This header contains utilities for command line arguments.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_OPTIONS_OPTIONUTILS_H
#define LLVM_CLANG_OPTIONS_OPTIONUTILS_H

#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/LLVM.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/Option/OptSpecifier.h"
#include <string>
#include <utility>

namespace llvm {

namespace opt {
class Arg;
class Visibility;

class ArgList;

} // namespace opt

} // namespace llvm

namespace clang {

/// Return the value of the last argument as an integer, or a default. If Diags
/// is non-null, emits an error if the argument is given, but non-integral.
int getLastArgIntValue(const llvm::opt::ArgList &Args,
                       llvm::opt::OptSpecifier Id, int Default,
                       DiagnosticsEngine *Diags = nullptr, unsigned Base = 0);

inline int getLastArgIntValue(const llvm::opt::ArgList &Args,
                              llvm::opt::OptSpecifier Id, int Default,
                              DiagnosticsEngine &Diags, unsigned Base = 0) {
  return getLastArgIntValue(Args, Id, Default, &Diags, Base);
}

uint64_t getLastArgUInt64Value(const llvm::opt::ArgList &Args,
                               llvm::opt::OptSpecifier Id, uint64_t Default,
                               DiagnosticsEngine *Diags = nullptr,
                               unsigned Base = 0);

inline uint64_t getLastArgUInt64Value(const llvm::opt::ArgList &Args,
                                      llvm::opt::OptSpecifier Id,
                                      uint64_t Default,
                                      DiagnosticsEngine &Diags,
                                      unsigned Base = 0) {
  return getLastArgUInt64Value(Args, Id, Default, &Diags, Base);
}

// Parse -mprefer-vector-width=. Return the Value string if well-formed.
// Otherwise, return an empty string and issue a diagnosic message if needed.
StringRef parseMPreferVectorWidthOption(clang::DiagnosticsEngine &Diags,
                                        const llvm::opt::ArgList &Args);

// Parse -mrecip. Return the Value string if well-formed.
// Otherwise, return an empty string and issue a diagnosic message if needed.
StringRef parseMRecipOption(clang::DiagnosticsEngine &Diags,
                            const llvm::opt::ArgList &Args);

/// Get the directory where the compiler headers reside, relative to the
/// compiler binary path \p BinaryPath.
std::string GetResourcesPath(StringRef BinaryPath);

/// Get the directory where the compiler headers reside, relative to the
/// compiler binary path (found by the passed in arguments).
///
/// \param Argv0 The program path (from argv[0]), for finding the builtin
/// compiler path.
/// \param MainAddr The address of main (or some other function in the main
/// executable), for finding the builtin compiler path.
std::string GetResourcesPath(const char *Argv0, void *MainAddr);

/// Parse a space-separated command line with escaped spaces and backslashes.
llvm::Expected<llvm::SmallVector<llvm::SmallString<8>>>
parseEscapedCommandLine(const char *CommandLine);

/// Parses \p Words (options and inputs, without the program name) with the
/// driver's option table for \p Vis and calls \p F for each, in order, with
/// the words it took: the options as the compiler reads them (spellings,
/// aliases, joined and separate values). Unknown options and inputs come too
/// (the kinds UnknownClass and InputClass).
void forEachOption(
    ArrayRef<std::string> Words, llvm::opt::Visibility Vis,
    llvm::function_ref<void(const llvm::opt::Arg &, ArrayRef<std::string>)> F);

/// The module name and the file of a -fmodule-file= value
/// ([<name>=]<file>), split as the compiler splits it: at the first =; the
/// name is empty without one.
std::pair<StringRef, StringRef> splitModuleFileValue(StringRef Value);

} // namespace clang

#endif // LLVM_CLANG_OPTIONS_OPTIONUTILS_H
