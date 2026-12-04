//===----------------------------------------------------------------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// <experimental/reflection>
//
// [reflection]

// RUN: %clang_cc1 -std=c++26 -freflection -emit-module-interface -o %t.pcm -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// G2 predicates. Adapted from bloomberg/clang-p2996, branch p2996, commit
// 562409c7942, libcxx/test/std/experimental/reflection/linkage-and-storage-class.pass.cpp: the
// declarations and assertions that use only predicates; those that need
// metafunctions of other groups (members_of, type_of, reflect_constant,
// substitute, is_complete_type, ...) or the standard library are left out
// until R4 ports the whole test with libc++.

// Changed from the source, following [basic.link] (and the GCC fork): a
// named namespace and a template declared at namespace scope have external
// linkage (the source expects no linkage). The global namespace has no name,
// so no linkage (as the GCC fork since 33dd6be13b5, has_linkage1.C).

module;

#include <meta>

using namespace std::meta;

                         // ==========================
                         // storage_class_and_duration
                         // ==========================

namespace storage_class_and_duration {
struct S {
    int nsdm;
    static_assert(!has_static_storage_duration(^^nsdm));
    static_assert(!has_thread_storage_duration(^^nsdm));
    static_assert(!has_automatic_storage_duration(^^nsdm));
    static_assert(is_nonstatic_data_member(^^nsdm));
    static_assert(!is_static_member(^^nsdm));

    static inline int sdm;
    static_assert(has_static_storage_duration(^^sdm));
    static_assert(!has_thread_storage_duration(^^sdm));
    static_assert(!has_automatic_storage_duration(^^sdm));
    static_assert(!is_nonstatic_data_member(^^sdm));
    static_assert(is_static_member(^^sdm));

    static thread_local int stdm;
    static_assert(!has_static_storage_duration(^^stdm));
    static_assert(has_thread_storage_duration(^^stdm));
    static_assert(!has_automatic_storage_duration(^^stdm));
    static_assert(!is_nonstatic_data_member(^^stdm));
    static_assert(is_static_member(^^stdm));
};

extern int i0;
static_assert(has_static_storage_duration(^^i0));
static_assert(!has_thread_storage_duration(^^i0));
static_assert(!has_automatic_storage_duration(^^i0));

int i1;
static_assert(has_static_storage_duration(^^i1));
static_assert(!has_thread_storage_duration(^^i1));
static_assert(!has_automatic_storage_duration(^^i1));

[[maybe_unused]] static int i2;
static_assert(has_static_storage_duration(^^i2));
static_assert(!has_thread_storage_duration(^^i2));
static_assert(!has_automatic_storage_duration(^^i2));

thread_local int i3;
static_assert(!has_static_storage_duration(^^i3));
static_assert(has_thread_storage_duration(^^i3));
static_assert(!has_automatic_storage_duration(^^i3));

[[maybe_unused]] static thread_local int i4;
static_assert(!has_static_storage_duration(^^i4));
static_assert(has_thread_storage_duration(^^i4));
static_assert(!has_automatic_storage_duration(^^i4));

template <auto V> struct TCls {};

}  // namespace storage_class_and_duration

                                   // =======
                                   // linkage
                                   // =======

namespace linkage {
int global;
[[maybe_unused]] static int s_global;

namespace { struct internal_linkage_type; }
struct external_linkage_type;
using Alias = external_linkage_type;

void fn();

static_assert(has_linkage(^^global));
static_assert(!has_internal_linkage(^^global));
static_assert(!has_module_linkage(^^global));
static_assert(has_external_linkage(^^global));

static_assert(has_linkage(^^s_global));
static_assert(has_internal_linkage(^^s_global));
static_assert(!has_module_linkage(^^s_global));
static_assert(!has_external_linkage(^^s_global));

static_assert(has_linkage(^^internal_linkage_type));
static_assert(has_internal_linkage(^^internal_linkage_type));
static_assert(!has_module_linkage(^^internal_linkage_type));
static_assert(!has_external_linkage(^^internal_linkage_type));

static_assert(has_linkage(^^external_linkage_type));
static_assert(!has_internal_linkage(^^external_linkage_type));
static_assert(!has_module_linkage(^^external_linkage_type));
static_assert(has_external_linkage(^^external_linkage_type));

static_assert(!has_linkage(^^Alias));
static_assert(!has_internal_linkage(^^Alias));
static_assert(!has_module_linkage(^^Alias));
static_assert(!has_external_linkage(^^Alias));

static_assert(has_linkage(^^fn));
static_assert(!has_internal_linkage(^^fn));
static_assert(!has_module_linkage(^^fn));
static_assert(has_external_linkage(^^fn));

void fn() {
  struct S { static void fn(); };
  static_assert(!has_linkage(^^S::fn));
  static_assert(!has_internal_linkage(^^S::fn));
  static_assert(!has_module_linkage(^^S::fn));
  static_assert(!has_external_linkage(^^S::fn));
}

template <typename T> struct TCls;
template <typename T> void TFn();
template <typename T> int TVar;

static_assert(!has_linkage(^^::));
static_assert(has_linkage(^^::linkage));
static_assert(!has_linkage(^^int));
static_assert(has_linkage(^^TCls));
static_assert(has_linkage(^^TFn));
static_assert(has_linkage(^^TVar));
static_assert(!has_internal_linkage(^^::));
static_assert(!has_internal_linkage(^^::linkage));
static_assert(!has_internal_linkage(^^int));
static_assert(!has_internal_linkage(^^TCls));
static_assert(!has_internal_linkage(^^TFn));
static_assert(!has_internal_linkage(^^TVar));
static_assert(!has_module_linkage(^^::));
static_assert(!has_module_linkage(^^::linkage));
static_assert(!has_module_linkage(^^int));
static_assert(!has_module_linkage(^^TCls));
static_assert(!has_module_linkage(^^TFn));
static_assert(!has_module_linkage(^^TVar));
static_assert(!has_external_linkage(^^::));
static_assert(has_external_linkage(^^::linkage));
static_assert(!has_external_linkage(^^int));
static_assert(has_external_linkage(^^TCls));
static_assert(has_external_linkage(^^TFn));
static_assert(has_external_linkage(^^TVar));
}  // namespace linkage

export module test_module;
namespace linkage {
int module_global;
void module_fn();
struct module_linkage_type;

static_assert(has_linkage(^^module_global));
static_assert(!has_internal_linkage(^^module_global));
static_assert(has_module_linkage(^^module_global));
static_assert(!has_external_linkage(^^module_global));

static_assert(has_linkage(^^module_fn));
static_assert(!has_internal_linkage(^^module_fn));
static_assert(has_module_linkage(^^module_fn));
static_assert(!has_external_linkage(^^module_fn));

static_assert(has_linkage(^^module_linkage_type));
static_assert(!has_internal_linkage(^^module_linkage_type));
static_assert(has_module_linkage(^^module_linkage_type));
static_assert(!has_external_linkage(^^module_linkage_type));

}  // namespace linkage

