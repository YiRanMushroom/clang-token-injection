//===--- structured.cpp - Native metafunctions, structured interface ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "macros.h"

#include <token_injection_native.hpp>

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

//===----------------------------------------------------------------------===//
// On the C table
//===----------------------------------------------------------------------===//

extern "C" tin_result make_accessors(const tin_api *Api, tin_seq Args,
                                     tin_seq *Result) {
  tin_info Class = Api->seq_size(Args) == 1
                       ? Api->token_entity(Api->seq_at(Args, 0))
                       : 0;
  if (!Class || !Api->is_class_type(Class))
    return {false, "make_accessors: expected \\(^^C) for a class C"};

  // Asked once for the number, then for the members.
  std::vector<tin_info> Members(Api->nonstatic_data_members_of(Class, nullptr, 0));
  Api->nonstatic_data_members_of(Class, Members.data(),
                                 static_cast<uint32_t>(Members.size()));

  tin_seq Out = Api->seq_new();
  for (tin_info M : Members) {
    std::string Name = Api->identifier_of(M);
    tin_info Type = Api->type_of(M);
    Api->seq_append_entity(Out, Type);
    Api->seq_append_text(
        Out, (" const& get_" + Name + "() const { return " + Name + "; }\n")
                 .c_str());
    Api->seq_append_text(Out, ("void set_" + Name + "(").c_str());
    Api->seq_append_entity(Out, Type);
    Api->seq_append_text(Out, (" const& v) { " + Name + " = v; }\n").c_str());
  }
  *Result = Out;
  return {true, nullptr};
}

extern "C" tin_result report_second(const tin_api *Api, tin_seq Args,
                                    tin_seq *Result) {
  Api->warning_at(Api->seq_at(Args, 0), "first argument is suspicious");
  Api->error_at(Api->seq_at(Args, 1), "second argument rejected");
  Api->note_at(Api->seq_at(Args, 2), "third argument noted");
  *Result = Api->seq_new();
  return {true, nullptr};
}

extern "C" tin_result needs_v99(const tin_api *Api, tin_seq Args,
                                tin_seq *Result) {
  return tin::run<99>(Api, Args, Result,
                      [](tin::token_sequence In) { return In; });
}

extern "C" tin_result bad_handle(const tin_api *Api, tin_seq Args,
                                 tin_seq *Result) {
  (void)Args;
  (void)Api->seq_at(12345, 0);
  *Result = Api->seq_new();
  return {true, nullptr};
}

//===----------------------------------------------------------------------===//
// Through the C++ layer
//===----------------------------------------------------------------------===//

tin_result describe_fields(const tin_api *Api, tin_seq Args, tin_seq *Result) {
  return tin::run(Api, Args, Result, [](tin::token_sequence In) {
    if (In.size() != 1 || !In[0].entity())
      throw tin::exception("describe_fields: expected \\(^^C)");
    // Checked narrowing: fails for anything but a class type.
    auto Class = tin::typed::handle(In[0].entity())
                     .into<tin::typed::class_type>();
    std::vector<tin::typed::data_member> Fields = Class.get_data_members();

    std::string Names, Calls;
    for (const auto &F : Fields)
      Names += "\"" + std::string(F.get_identifier()) + "\", ";
    tin::token_sequence Out;
    Out += "static constexpr const char *field_names[] = { " + Names + "};\n";
    Out += "static constexpr int field_count = " +
           std::to_string(Fields.size()) + ";\n";
    Out += "template<class F> void for_each_field(F f) {";
    for (const auto &F : Fields) {
      Out += "f(\"" + std::string(F.get_identifier()) + "\", this->";
      Out += F; // the member as an entity token
      Out += ");";
    }
    Out += "}\n";
    return Out;
  });
}

tin_result read_text(const tin_api *Api, tin_seq Args, tin_seq *Result) {
  return tin::run<2>(Api, Args, Result, [](tin::token_sequence In) {
    std::string Lit(In[0].spelling().value_or(""));
    if (Lit.size() < 2 || Lit.front() != '"')
      throw tin::token_error(In[0], "read_text: expected a string literal");
    std::string Path = Lit.substr(1, Lit.size() - 2);
    std::ifstream File(Path, std::ios::binary);
    if (!File)
      throw tin::token_error(In[0], "read_text: cannot open " + Path);
    tin::depend_on_file(Path);
    std::string Text = "\"";
    for (auto I = std::istreambuf_iterator<char>(File),
              E = std::istreambuf_iterator<char>();
         I != E; ++I) {
      if (*I == '\n')
        Text += "\\n";
      else if (*I == '"' || *I == '\\')
        (Text += '\\') += *I;
      else if (*I != '\r')
        Text += *I;
    }
    tin::token_sequence Out;
    Out += Text + "\"";
    return Out;
  });
}

namespace {
/// Builds the constexpr variables that v2.cpp and v3.cpp check.
struct Facts {
  tin::token_sequence Out;

  void number(const char *Name, long long V) {
    Out += std::string("constexpr long long ") + Name + " = " +
           std::to_string(V) + ";";
  }
  void text(const char *Name, std::string_view V) {
    Out += std::string("constexpr const char *") + Name + " = \"" +
           std::string(V) + "\";";
  }
  void entity(const char *Prefix, tin::info R) {
    Out += Prefix;
    Out += R;
    Out += ";";
  }
  /// The message of the tin::exception that \p F throws ("no error").
  template <class F> void error(const char *Name, F &&Fn) {
    std::string Message = "no error";
    try {
      Fn();
    } catch (const tin::exception &E) {
      Message = E.what();
    }
    text(Name, Message);
  }
};
} // namespace

tin_result v2_facts(const tin_api *Api, tin_seq Args, tin_seq *Result) {
  return tin::run<2>(Api, Args, Result, [](tin::token_sequence In) {
    tin::info Class = In[0].entity(); // a public and a private member
    tin::info Spec = In[1].entity();  // a class template specialization
    tin::info Enum = In[2].entity();
    tin::info Derived = In[3].entity(); // one base
    tin::info Point = In[4].entity();   // geo2::P
    Facts F;

    std::vector<tin::info> Members = tin::nonstatic_data_members_of(Class);
    F.number("n_fields", Members.size());
    F.number("first_public", tin::is_public(Members[0]));
    F.number("second_private", tin::is_private(Members[1]));
    // One handle per reflection.
    F.number("same_type_handle",
             tin::type_of(Members[0]) == tin::type_of(Members[0]));
    F.number("same_members", tin::members_of(Class) == tin::members_of(Class));
    // The three access contexts; current() is the scope that calls
    // native_call (the global namespace in v2.cpp).
    using Infos = std::vector<tin::info>;
    F.number("n_unchecked",
             tin::invoke<Infos>("nonstatic_data_members_of", Class).size());
    F.number("n_unprivileged",
             tin::invoke<Infos>("nonstatic_data_members_of", Class,
                                tin::access::unprivileged)
                 .size());
    F.number("n_current", tin::invoke<Infos>("nonstatic_data_members_of",
                                             Class, tin::access::current)
                              .size());
    F.number("size", tin::size_of(Class));
    F.number("n_targs", tin::template_arguments_of(Spec).size());
    F.number("n_enumerators", tin::enumerators_of(Enum).size());
    F.number("n_bases", tin::bases_of(Derived).size());
    F.number("has_dmi", tin::has_default_member_initializer(Members[1]));
    F.number("resubstituted",
             tin::substitute(tin::template_of(Spec),
                             tin::template_arguments_of(Spec)) == Spec);
    F.error("template_of_error", [&] { tin::template_of(Class); });

    // lookup gives the handles of the entity tokens.
    F.number("lookup_same", tin::lookup("geo2::P") == Point &&
                                tin::lookup("::geo2::P") == Point);
    F.number("lookup_global",
             tin::lookup("::") == tin::parent_of(tin::parent_of(Point)));
    F.number("lookup_template", tin::lookup("S") == tin::template_of(Spec));
    F.error("lookup_error", [] { tin::lookup("geo2::nope"); });

    // member_offset in bits, source_location as "file:line:column".
    F.number("c_offset_bits",
             tin::offset_of(tin::nonstatic_data_members_of(Point)[1]));
    F.text("cls_location", tin::source_location_of(Class));
    F.entity("using first_type = ", tin::type_of(Members[0]));
    return F.Out;
  });
}

tin_result v3_facts(const tin_api *Api, tin_seq Args, tin_seq *Result) {
  return tin::run<3>(Api, Args, Result, [Api](tin::token_sequence In) {
    using tin::info;
    using tin::invoke;
    using tin::lookup;
    info Square = In[0].entity(); // a function
    info Twice = In[1].entity();  // a function template
    Facts F;

    // extract<T> and reflect_constant (substitute, then invoke).
    F.number("ex_int", tin::extract<int>(tin::reflect_constant(42)));
    F.number("ex_bool", tin::extract<bool>(tin::reflect_constant(true)));
    F.number("ex_char", tin::extract<char>(tin::reflect_constant('c')));
    F.number("ex_double_x4", static_cast<long long>(
                                 tin::extract<double>(tin::reflect_constant(2.5)) * 4));
    F.text("ex_string", tin::extract<std::string>(
                            invoke<info>("reflect_constant_string", "abc")));
    // A template of std::meta by reflection: T is long long (INT).
    info FortyTwo = invoke<info>(lookup("std::meta::reflect_constant"), 42);
    F.number("ex_info_is_value", invoke<bool>("is_value", FortyTwo) &&
                                     tin::extract<long long>(FortyTwo) == 42);

    // Functions of the program: from an entity token, by lookup, a static
    // member function.
    F.number("sq", invoke<int>(Square, 7));
    F.number("sq_lookup", invoke<int>(lookup("lib::square"), 8));
    F.number("sq_same", lookup("lib::square") == Square);
    F.number("st", invoke<int>(lookup("lib::S::st"), 1));
    // A function template: deduced (INT is long long, DOUBLE double) or
    // substituted first.
    F.number("tw", invoke<long long>(Twice, 21));
    F.number("tw_double_x4",
             static_cast<long long>(invoke<double>(Twice, 1.25) * 4));
    F.number("tw_short",
             invoke<int>(tin::substitute(Twice, {lookup("short")}), 9));

    // A reflection argument is its value where the parameter is not info.
    F.number("sq_value", invoke<int>(Square, tin::reflect_constant(5)));
    F.number("sq_variable", invoke<int>(Square, lookup("lib::g")));
    F.number("tw_value", invoke<int>(Twice, tin::reflect_constant(6)));
    F.number("add_info", invoke<int>(lookup("lib::add_info"),
                                     tin::reflect_constant(4),
                                     tin::reflect_constant(6)));

    // Results without a kind of their own come back as reflections.
    info Green = invoke<info>(lookup("lib::pick"), 1);
    F.number("green_is_value", invoke<bool>("is_value", Green));
    F.entity("constexpr auto picked = ", Green);
    F.entity("constexpr auto made = ", invoke<info>(lookup("lib::mk"), 3));
    info Ref = invoke<info>(lookup("lib::ref_g"));
    F.number("ref_is_object", invoke<bool>("is_object", Ref));
    F.number("ref_value", tin::extract<int>(Ref));
    // Pointer to char and std::string: STRING; void: NONE.
    F.text("hello", invoke<std::string_view>(lookup("lib::hello")));
    F.text("str3", invoke<std::string_view>(lookup("lib::str"), 3));
    invoke<void>(lookup("lib::nothing"));
    tin_value None{};
    Api->invoke_info(lookup("lib::nothing").handle(), nullptr, 0, &None);
    F.number("void_kind", None.kind);

    // The failures, as their messages.
    F.error("e_not_fn", [&] { invoke<int>(lookup("lib::pt"), 1); });
    F.error("e_deduce", [&] { invoke<int>(Twice); });
    F.error("e_no_match", [&] { invoke<int>(Square, "seven"); });
    F.error("e_arg", [&] { invoke<int>(Square, lookup("int")); });
    F.error("e_not_constant",
            [&] { invoke<int>(lookup("lib::runtime_only"), 1); });
    F.error("e_throw", [&] { invoke<int>(lookup("lib::thrower"), 1); });
    F.error("e_meta_throw", [&] { invoke<int>(lookup("lib::meta_thrower")); });
    F.error("e_not_structural", [&] { invoke<info>(lookup("lib::ints")); });
    F.error("e_result_kind", [&] { invoke<int>(lookup("lib::hello")); });
    F.error("e_member", [&] { invoke<int>(lookup("lib::S::mem"), 1); });
    return F.Out;
  });
}
