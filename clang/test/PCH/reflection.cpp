// RUN: %clang_cc1 -std=c++26 -freflection -include %S/reflection_include.h -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -x c++-header %S/reflection_include.h -emit-pch -o %t
// RUN: %clang_cc1 -std=c++26 -freflection -include-pch %t -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -include %S/reflection_include.h -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -x c++-header %S/reflection_include.h -emit-pch -o %t.new
// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -include-pch %t.new -fsyntax-only -verify %s
// expected-no-diagnostics

static_assert(^^int == ^^int);
static_assert(^^int != ^^double);
static_assert(info{} != ^^int);
static_assert(__is_same(decltype(^^int), info));
static_assert(__is_same(decltype(^^double), info));

static_assert(record == ^^Record);
static_assert(alias == ^^Alias);
static_assert(__is_same(Reflected<record>, Reflected<^^Record>));

static_assert(typename_type == ^^int);
static_assert(written_type<WithType>() == ^^int);
static_assert(__is_same(Reflected<typename_type>, Reflected<^^int>));

static_assert(AliasTemplates::defaulted == ^^AliasTemplates::Defaults<int, int>);
static_assert(AliasTemplates::number == ^^AliasTemplates::Numbers<2, 3>);
static_assert(AliasTemplates::packed == ^^AliasTemplates::Pack<int, Record>);
static_assert(AliasTemplates::dependent<float>() == ^^AliasTemplates::Defaults<float>);
static_assert(AliasTemplates::pack<int, Record>() == AliasTemplates::packed);
static_assert(__is_same(decltype(AliasTemplates::defaulted_argument),
                       Reflected<^^AliasTemplates::Defaults<int>>));
static_assert(__is_same(decltype(AliasTemplates::number_argument),
                       Reflected<^^AliasTemplates::Numbers<2>>));
static_assert(__is_same(decltype(AliasTemplates::pack_argument),
                       Reflected<^^AliasTemplates::Pack<int, Record>>));
static_assert(__is_same(decltype(AliasTemplates::ordinary_alias_argument),
                       Reflected<^^Alias>));

static_assert(AliasTemplates::nested ==
              ^^AliasTemplates::Reflection<^^AliasTemplates::Defaults<int>>);
static_assert(__is_same(decltype(AliasTemplates::nested_argument),
                       Reflected<^^AliasTemplates::Reflection<^^AliasTemplates::Defaults<int>>>));

static_assert(identity<^^int>() == ^^int);
static_assert(identity<info{}>() == info{});
static_assert(identity<alias>() == alias);
static_assert(identity<AliasTemplates::defaulted>() == AliasTemplates::defaulted);

static_assert(Kinds::global_ns == ^^::);
static_assert(Kinds::ns == ^^Kinds::N);
static_assert(Kinds::inner == ^^Kinds::N::Inner);
static_assert(Kinds::ns_alias == ^^Kinds::NA);
static_assert(Kinds::ns_alias != Kinds::ns);
static_assert(Kinds::var == ^^Kinds::v);
static_assert(Kinds::enumerator == ^^Kinds::e2);
static_assert(Kinds::enumerator != ^^Kinds::e1);
static_assert(Kinds::field == ^^Kinds::C::m);
static_assert(Kinds::static_member == ^^Kinds::C::s);
static_assert(Kinds::member_function == ^^Kinds::C::f);
static_assert(Kinds::class_template == ^^Kinds::CT);
static_assert(Kinds::function_template == ^^Kinds::ft);
static_assert(Kinds::variable_template == ^^Kinds::vt);
static_assert(Kinds::concept_reflection == ^^Kinds::Co);
static_assert(Kinds::alias_template == ^^Kinds::AT);
static_assert(Kinds::binding == ^^Kinds::b1);
static_assert(Kinds::binding != ^^Kinds::b2);
static_assert(Kinds::function == ^^Kinds::g);
static_assert(Kinds::specialization == ^^Kinds::vt<int>);

static_assert(__is_same(decltype(Kinds::global_ns_argument), Reflected<^^::>));
static_assert(__is_same(decltype(Kinds::ns_alias_argument),
                        Reflected<^^Kinds::NA>));
static_assert(__is_same(decltype(Kinds::enumerator_argument),
                        Reflected<^^Kinds::e2>));
static_assert(__is_same(decltype(Kinds::field_argument),
                        Reflected<^^Kinds::C::m>));
static_assert(__is_same(decltype(Kinds::class_template_argument),
                        Reflected<^^Kinds::CT>));
static_assert(__is_same(decltype(Kinds::concept_argument),
                        Reflected<^^Kinds::Co>));
static_assert(__is_same(decltype(Kinds::binding_argument),
                        Reflected<^^Kinds::b1>));
static_assert(__is_same(decltype(Kinds::function_argument),
                        Reflected<^^Kinds::g>));
static_assert(!__is_same(decltype(Kinds::field_argument),
                         Reflected<^^Kinds::C::s>));

static_assert(Kinds::body_entity() == ^^Kinds::C::m);
static_assert(Kinds::body_namespace() == ^^Kinds::NA);
static_assert(Kinds::body_parameter(0) == Kinds::body_parameter(1));
static_assert(Kinds::body_dependent<Kinds::C>() == ^^Kinds::C::s);
static_assert(Kinds::body_template<Kinds::CT>() == ^^Kinds::CT);
