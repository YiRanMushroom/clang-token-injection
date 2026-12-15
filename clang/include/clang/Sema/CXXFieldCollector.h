//===- CXXFieldCollector.h - Utility class for C++ class semantic analysis ===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file provides CXXFieldCollector that is used during parsing & semantic
//  analysis of C++ classes.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_CXXFIELDCOLLECTOR_H
#define LLVM_CLANG_SEMA_CXXFIELDCOLLECTOR_H

#include "clang/Basic/LLVM.h"
#include "llvm/ADT/SmallVector.h"

namespace clang {
  class FieldDecl;

/// CXXFieldCollector - Used to keep track of CXXFieldDecls during parsing of
/// C++ classes.
class CXXFieldCollector {
  /// Fields - Contains all FieldDecls collected during parsing of a C++
  /// class. When a nested class is entered, its fields are appended to the
  /// fields of its parent class, when it is exited its fields are removed.
  SmallVector<FieldDecl*, 32> Fields;

  /// FieldCount - Each entry represents the number of fields collected during
  /// the parsing of a C++ class. When a nested class is entered, a new field
  /// count is pushed, when it is exited, the field count is popped.
  SmallVector<size_t, 4> FieldCount;

  // Example:
  //
  // class C {
  //   int x,y;
  //   class NC {
  //     int q;
  //     // At this point, Fields contains [x,y,q] decls and FieldCount contains
  //     // [2,1].
  //   };
  //   int z;
  //   // At this point, Fields contains [x,y,z] decls and FieldCount contains
  //   // [3].
  // };

public:
  /// StartClass - Called by Sema::ActOnStartCXXClassDef.
  void StartClass() { FieldCount.push_back(0); }

  /// Add - Called by Sema::ActOnCXXMemberDeclarator.
  void Add(FieldDecl *D) {
    Fields.push_back(D);
    ++FieldCount.back();
  }

  /// The number of classes being parsed: the segment of the innermost one is
  /// getNumClasses() - 1, that of the outermost one 0.
  unsigned getNumClasses() const { return FieldCount.size(); }

  /// Adds \p D at the end of the fields of the class of segment \p Segment,
  /// which may enclose the innermost class (token injection).
  void Add(FieldDecl *D, unsigned Segment) {
    Fields.insert(Fields.begin() + getSegmentEnd(Segment), D);
    ++FieldCount[Segment];
  }

  /// The fields of the class of segment \p Segment (token injection).
  ArrayRef<FieldDecl *> getFields(unsigned Segment) const {
    size_t End = getSegmentEnd(Segment);
    return ArrayRef<FieldDecl *>(Fields).slice(End - FieldCount[Segment],
                                               FieldCount[Segment]);
  }

  /// Removes \p D from the fields of the class of segment \p Segment (token
  /// injection). Returns false if it is not one of them.
  bool Remove(FieldDecl *D, unsigned Segment) {
    size_t End = getSegmentEnd(Segment);
    for (size_t I = End - FieldCount[Segment]; I != End; ++I) {
      if (Fields[I] == D) {
        Fields.erase(Fields.begin() + I);
        --FieldCount[Segment];
        return true;
      }
    }
    return false;
  }

  /// The number of fields of the class of segment \p Segment (token
  /// injection).
  size_t getNumFields(unsigned Segment) const { return FieldCount[Segment]; }

  /// Keeps the first \p N fields of the class of segment \p Segment (token
  /// injection: an undo of a parse that added the others).
  void Truncate(unsigned Segment, size_t N) {
    size_t End = getSegmentEnd(Segment);
    size_t Begin = End - FieldCount[Segment];
    Fields.erase(Fields.begin() + Begin + N, Fields.begin() + End);
    FieldCount[Segment] = N;
  }

  /// getCurNumField - The number of fields added to the currently parsed class.
  size_t getCurNumFields() const {
    assert(!FieldCount.empty() && "no currently-parsed class");
    return FieldCount.back();
  }

  /// getCurFields - Pointer to array of fields added to the currently parsed
  /// class.
  FieldDecl **getCurFields() { return &*(Fields.end() - getCurNumFields()); }

  /// FinishClass - Called by Sema::ActOnFinishCXXClassDef.
  void FinishClass() {
    Fields.resize(Fields.size() - getCurNumFields());
    FieldCount.pop_back();
  }

private:
  /// The fields of a class come before those of the classes nested in it.
  size_t getSegmentEnd(unsigned Segment) const {
    assert(Segment < FieldCount.size() && "no such class being parsed");
    size_t End = Fields.size();
    for (unsigned I = Segment + 1, N = FieldCount.size(); I != N; ++I)
      End -= FieldCount[I];
    return End;
  }
};

} // end namespace clang

#endif
