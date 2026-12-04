//===--- wire_native.cpp - Native metafunctions with wire types -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Wire types in native code (version 3 of the table): values of class types
// cross the boundary as lists, without layout assumptions.
//
//===----------------------------------------------------------------------===//

#define TOKEN_INJECTION_RUNTIME
#include "macros.h"
#include "wire.hpp"

#include <string>

// \(std::meta::wire_token(s)) for a geo3::shape s -> facts about the round
// trips, as constexpr variables and a consteval function that wire.cpp
// checks.
tin_result wire_facts(const tin_api *Api, tin_seq Args, tin_seq *Result) {
  namespace gn = gtl::native;
  return gn::run<3>(Api, Args, Result, [](gn::token_sequence In) {
    using gn::invoke;
    using gn::lookup;
    gn::token_sequence Out;
    auto Num = [&](const char *Name, long long V) {
      Out += std::string("constexpr long long ") + Name + " = " +
             std::to_string(V) + ";";
    };
    auto Text = [&](const char *Name, const std::string &V) {
      Out += std::string("constexpr const char *") + Name + " = \"" + V +
             "\";";
    };
    auto Error = [&](const char *Name, auto F) {
      std::string Msg = "no error";
      try {
        F();
      } catch (const gn::exception &E) {
        Msg = E.what();
      }
      Text(Name, Msg);
    };

    // Compile time -> native: the value token of std::meta::wire_token(s).
    geo3::shape S = gn::value_of<geo3::shape>(In[0]);
    Text("s_name", S.name);
    Num("s_n", S.n);
    Num("s_type_int", S.type == lookup("int"));
    Num("s_v", S.v.size() == 2 ? S.v[0] * 10 + S.v[1] : -1);
    Text("s_tag", std::to_string(S.t.id) + ":" + S.t.label);
    Num("s_tags", S.tags.size());
    Num("s_w_x4", (long long)(S.w * 4));
    Num("s_ok", S.ok);
    Num("s_u", S.u);

    // Native -> compile time -> native: an argument and a result of a
    // constexpr function called by reflection.
    geo3::shape G = invoke<geo3::shape>(lookup("geo3::grow"), S);
    Text("g_name", G.name);
    Num("g_n", G.n);
    Num("g_v", G.v.size());
    Text("g_last_tag", G.tags.back().label);
    Num("g_type_long", G.type == lookup("long"));
    Num("g_count", invoke<int>(lookup("geo3::count_tags"), G));
    // An empty vector and an empty string.
    geo3::shape E{"", 0, lookup("void"), {}, {0, ""}, {}, 0.0, false, 0};
    geo3::shape E2 = invoke<geo3::shape>(lookup("geo3::identity"), E);
    Num("e_empty", E2.name.empty() && E2.v.empty() && E2.tags.empty() &&
                       E2.type == lookup("void"));

    // Native -> compile time: a value token in the result.
    Out += "consteval geo3::shape grown() { return ";
    gn::append_value(Out, lookup("geo3::shape"), G);
    Out += "; }";

    // Mismatches, both directions.
    Error("e_check_in", [&] {
      invoke<int>(lookup("geo3::take_skew"), geo3::skew{1, 2});
    });
    Error("e_check_out", [&] { invoke<geo3::skew>(lookup("geo3::make_skew")); });
    Error("e_count_in",
          [&] { invoke<int>(lookup("geo3::take_few"), geo3::few{1}); });
    Error("e_count_out", [&] { invoke<geo3::few>(lookup("geo3::make_few")); });
    Error("e_kind_in", [&] {
      invoke<int>(lookup("geo3::take_kinded"), geo3::kinded{"x", 2});
    });
    Error("e_kind_out",
          [&] { invoke<geo3::kinded>(lookup("geo3::make_kinded")); });
    Error("e_append", [&] {
      gn::token_sequence T;
      gn::append_value(T, lookup("geo3::skew"), geo3::skew{1, 2});
    });
    Error("e_not_wire",
          [&] { invoke<int>(lookup("geo3::twice"), geo3::few{1}); });
    // A list for a parameter of another wire type: decoded as that type.
    Error("e_other_type",
          [&] { invoke<int>(lookup("geo3::count_tags"), geo3::few{1}); });
    return Out;
  });
}
