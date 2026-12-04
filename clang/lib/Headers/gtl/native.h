/*===---- gtl/native.h - Native metafunction interface ----------------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 * The gtl support library: project-written, shared verbatim with the GCC
 * fork (contrib/token-injection/include/gtl/); everything below this header
 * is identical there.
 *
 *===-----------------------------------------------------------------------===
 */

/* Structured interface for native metafunctions (std::meta::native_call).

   A native metafunction with this interface is

     tin_result fn (const tin_api *api, tin_seq args, tin_seq *result);

   (extern "C" or C++ linkage; the compiler chooses the interface by the
   declared signature of fn).  It receives its argument as a token sequence
   handle, asks questions through API, builds a new sequence and stores its
   handle in *RESULT, and returns { 1, NULL } on success or { 0, message }
   on failure (the message becomes a std::meta::exception).

   Everything that crosses the boundary is plain C: the table of function
   pointers below, fixed-width integers and NUL-terminated strings.  No C++
   type and no type of <meta> is involved, so a library can be built by any
   compiler or language with the C ABI of the host.

   Handles.  Tokens, token sequences and reflections are handles: small
   integers indexing a table that the compiler builds for ONE call of the
   native function.  0 is never a valid handle.  The compiler keeps every
   object behind a handle alive until the call returns and then discards
   the table; handles must not be kept from one call to the next.  A handle
   that is not valid for the call (or of the wrong kind) is rejected: the
   function returns 0 / NULL and, when the native function returns, the
   compiler reports an error at the call.

   Reflection handles are unique within a call: equal reflections (== on
   std::meta::info) always get the same tin_info, so comparing two
   tin_info values compares the reflections.  Token and sequence handles
   are not shared (every seq_at makes a new one).

   Strings returned by the compiler are owned by it and live until the call
   returns.

   Failures with the meaning of std::meta (identifier_of of something that
   has no identifier, type_of of a namespace, ...) are not errors of the
   compiler: the function returns 0 / NULL and last_error gives the message
   std::meta::exception would carry.

   Exports.  The compiler looks a native function up by its name in the
   shared library (the plain name for extern "C", the mangled name
   otherwise), so the library must export it.  TIN_EXPORT does that:

     extern "C" TIN_EXPORT tin_result my_macro (const tin_api *api,
                                                tin_seq args,
                                                tin_seq *result);

   It is dllexport on Windows and default visibility elsewhere
   (so -fvisibility=hidden builds work).  Define TIN_EXPORT before
   including this header to replace it.  The library never links against
   the compiler: everything it calls is reached through the tin_api table.

   Version 2 adds: invoke, which calls any std::meta function by name
   through the constant evaluator (the per-function members of version 1
   stay as fast paths); arrays of reflections (what a std::meta function
   returning std::vector<info> gives, and what one taking a range of
   reflections gets); diagnostics at the location of a token; and
   depend_on_file, which adds a file to the dependency output (-M, -MD,
   -MMD) of the translation unit.

   Version 3 adds invoke_info, which calls a function given as a
   reflection (any constexpr or consteval function, a function template
   with deduction, or a specialization made by substitute: explicit
   template arguments), lookup of fundamental type names ("int"), and
   lists of values (TIN_VALUE_LIST), through which values of class types
   cross the boundary without any layout assumption (wire types, see
   list_new below and <gtl/wire>).

   Version 4 changes no member of the table: it is the version of the wire
   format.  A list of a wire type carries the qualified name of the type
   after the check value (format 2), and the check value hashes that name
   and the kinds of the elements; the native layer requires version 4 for
   wire values.

   Native consteval functions (<gtl/native_eval>).  A consteval function
   declared at compile time with @native_consteval is defined as a call of
   one native entry per qualified name: the extern "C" structured function

     gtl_consteval__<part1>__<part2>...__<partN>

   for the qualified name part1::part2::...::partN (no leading ::, inline
   namespaces left out; parts must not begin or end with _ nor contain __,
   which keeps the encoding one-to-one).  Its argument tokens are the
   signature check value (an unsigned integer, gtl::native::wire::
   signature_check<R, P...>), a string literal with the signature text of
   the caller, then one value token per parameter; its result is one value
   token of the return type.  The entry picks the overload whose signature
   check value matches and fails, listing the signatures it has, when none
   does.  @native_consteval_implementation (native code built by this
   compiler) and TIN_CONSTEVAL (any C++17 compiler) define the entry.  */

#ifndef TOKEN_INJECTION_NATIVE_H
#define TOKEN_INJECTION_NATIVE_H

#include <stdint.h>

/* Export a native function from its shared library (see "Exports").  The
   GNU attribute spelling where it is understood (GCC, Clang and clang-cl,
   with or without Microsoft extensions), __declspec for MSVC.  */
#ifndef TIN_EXPORT
#if defined(_WIN32) || defined(__CYGWIN__)
#if defined(__GNUC__) || defined(__clang__)
#define TIN_EXPORT __attribute__((dllexport))
#else
#define TIN_EXPORT __declspec(dllexport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define TIN_EXPORT __attribute__((visibility("default")))
#else
#define TIN_EXPORT
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* The version of the table described here.  A compiler that provides a
   newer version provides every member of the older ones, in the same
   place; new members are only appended.  */
#define TIN_API_VERSION 4u

typedef uint32_t tin_handle;
typedef tin_handle tin_seq;    /* a token sequence */
typedef tin_handle tin_token;  /* one token */
typedef tin_handle tin_info;   /* a reflection */
typedef tin_handle tin_array;  /* an array of reflections (version 2) */
typedef tin_handle tin_list;   /* a list of values (version 3) */

/* A value passed to or returned by invoke (version 2).  */
enum
{
  TIN_VALUE_NONE = 0,
  TIN_VALUE_INFO = 1,    /* handle: a reflection */
  TIN_VALUE_INT = 2,     /* i */
  TIN_VALUE_UINT = 3,    /* u */
  TIN_VALUE_DOUBLE = 4,  /* d */
  TIN_VALUE_BOOL = 5,    /* i: 0 or 1 */
  TIN_VALUE_STRING = 6,  /* s: NUL-terminated */
  TIN_VALUE_ARRAY = 7,   /* handle: an array of reflections */
  TIN_VALUE_ACCESS = 8,  /* i: TIN_ACCESS_*, a std::meta::access_context */
  TIN_VALUE_LIST = 9     /* handle: a list of values (version 3) */
};

/* The access contexts invoke can pass (TIN_VALUE_ACCESS).  */
enum
{
  TIN_ACCESS_UNCHECKED = 0,     /* access_context::unchecked () */
  TIN_ACCESS_UNPRIVILEGED = 1,  /* access_context::unprivileged () */
  TIN_ACCESS_CURRENT = 2        /* access_context::current () where
                                   std::meta::native_call is called */
};

typedef struct tin_value
{
  uint32_t kind;    /* TIN_VALUE_* */
  uint32_t handle;  /* TIN_VALUE_INFO, TIN_VALUE_ARRAY, TIN_VALUE_LIST */
  union
  {
    int64_t i;
    uint64_t u;
    double d;
    const char *s;
  } v;
} tin_value;

/* What a structured native function returns; the same layout as
   std::meta::native_result.  */
typedef struct tin_result
{
#ifdef __cplusplus
  bool ok;
#else
  _Bool ok;
#endif
  const char *text;  /* failure message (ok == 0); ignored otherwise */
} tin_result;

/* token_kind: the values of std::meta::token_kind.  An entity token
   (an interpolated reflection, \(^^T)), a value token and other
   bound elements are TIN_TOKEN_ANNOTATION.  */
enum
{
  TIN_TOKEN_IDENTIFIER = 0,
  TIN_TOKEN_KEYWORD = 1,
  TIN_TOKEN_LITERAL = 2,
  TIN_TOKEN_PUNCTUATOR = 3,
  TIN_TOKEN_ANNOTATION = 4,
  TIN_TOKEN_UNKNOWN = 5
};

typedef struct tin_api
{
  uint32_t version;  /* TIN_API_VERSION of the compiler */
  uint32_t size;     /* sizeof (tin_api) of the compiler */

  /* Token level.  */
  uint32_t (*seq_size) (tin_seq s);
  tin_token (*seq_at) (tin_seq s, uint32_t i);   /* 0 if i >= size */
  int32_t (*token_kind) (tin_token t);           /* TIN_TOKEN_*, -1 */
  /* The spelling of an ordinary token; NULL for a bound element.  */
  const char *(*token_spelling) (tin_token t);
  /* The reflection behind an entity token; 0 for any other token.  */
  tin_info (*token_entity) (tin_token t);
  /* The constant of a value token as source text (42, 1.5e+0, ...); NULL
     for any other token.  */
  const char *(*token_value_text) (tin_token t);

  /* Reflection level: the names and semantics of std::meta.  Predicates
     return 1 or 0.  */
  const char *(*identifier_of) (tin_info r);
  const char *(*display_string_of) (tin_info r);
  int32_t (*has_identifier) (tin_info r);
  int32_t (*is_type) (tin_info r);
  int32_t (*is_class_type) (tin_info r);
  int32_t (*is_namespace) (tin_info r);
  int32_t (*is_function) (tin_info r);
  int32_t (*is_variable) (tin_info r);
  int32_t (*is_nonstatic_data_member) (tin_info r);
  int32_t (*is_class_member) (tin_info r);
  tin_info (*type_of) (tin_info r);
  tin_info (*parent_of) (tin_info r);
  tin_info (*dealias) (tin_info r);
  /* The members (access unchecked) in std::meta order: the number of
     them is returned, the first min (count, cap) are stored in OUT (which
     may be NULL when CAP is 0).  UINT32_MAX after a failure.  */
  uint32_t (*members_of) (tin_info r, tin_info *out, uint32_t cap);
  uint32_t (*nonstatic_data_members_of) (tin_info r, tin_info *out,
                                         uint32_t cap);

  /* Building a result.  The append functions return 1, or 0 after a
     failure.  */
  tin_seq (*seq_new) (void);
  /* TEXT is lexed (no preprocessing) and appended.  */
  int32_t (*seq_append_text) (tin_seq s, const char *text);
  /* An entity token standing for the reflection R.  */
  int32_t (*seq_append_entity) (tin_seq s, tin_info r);
  /* The tokens of OTHER, or the token T, as they are: bound elements stay
     bound elements.  */
  int32_t (*seq_append_seq) (tin_seq s, tin_seq other);
  int32_t (*seq_append_token) (tin_seq s, tin_token t);

  /* The message of the last failure of a call above (std::meta meaning or
     invalid handle), or NULL if there was none.  */
  const char *(*last_error) (void);

  /* Version 2.  Check api->version >= 2 before using these.  */

  /* Call std::meta::NAME with ARGS and store the result in *OUT; 1 on
     success, 0 after a failure (no such function, no matching overload,
     a std::meta::exception, a result type that cannot be returned), with
     the message in last_error.  Arguments: INFO, INT, UINT, DOUBLE, BOOL,
     STRING (a string literal of that text: converts to string_view and is
     a range of char) and ARRAY (an array of reflections: a range of info;
     not empty).  If no overload matches and one matches with
     std::meta::access_context::unchecked() appended, that one is called
     (members_of (r) is members_of (r, unchecked)).  Results: info -> INFO,
     bool -> BOOL, signed integer or enumeration -> INT, unsigned -> UINT,
     floating -> DOUBLE, string_view and u8string_view -> STRING,
     std::vector<info> -> ARRAY; small structs: std::meta::member_offset
     (offset_of) -> INT, the total number of bits (bytes * CHAR_BIT +
     bits); std::source_location (source_location_of) -> STRING
     "file:line:column".
     NAME "lookup" with one STRING "a::b::c" is not a std::meta function:
     it gives the reflection (INFO) of what that qualified name names,
     looked up from the global namespace ("::" alone is the global
     namespace, a leading "::" optional): a namespace, a type (an alias
     stays an alias), a template, a variable, an enumerator or a single
     function; not found, ambiguous or an overload set is a failure.  It
     stands for ^^a::b::c in code shared between compile time and native
     code.  Since version 3 a fundamental type name is accepted too, in
     one spelling each: void, bool, char, signed char, unsigned char,
     wchar_t, char8_t, char16_t, char32_t, short, unsigned short, int,
     unsigned (or unsigned int), long, unsigned long, long long,
     unsigned long long, float, double, long double, decltype(nullptr).
     Since version 3 invoke is a thin wrapper over the code of
     invoke_info (see there): a reflection argument where the parameter
     type is not std::meta::info is the value it reflects, and results
     of types without a kind of their own are reflections.  */
  int32_t (*invoke) (const char *name, const tin_value *args,
                     uint32_t nargs, tin_value *out);
  uint32_t (*array_size) (tin_array a);
  tin_info (*array_at) (tin_array a, uint32_t i);  /* 0 if i >= size */
  tin_array (*array_new) (void);
  int32_t (*array_append) (tin_array a, tin_info r);

  /* Diagnostics at the location of the token T (where it was written, for
     a token of the argument).  After an error_at the call fails as if the
     function had returned { 0, message of the first error } (unless it
     returns { 0, its own message }); several diagnostics may be issued
     before returning.  1, or 0 for an invalid handle.  */
  int32_t (*error_at) (tin_token t, const char *msg);
  int32_t (*warning_at) (tin_token t, const char *msg);
  int32_t (*note_at) (tin_token t, const char *msg);

  /* Add PATH to the dependency output of the translation unit (-M, -MD,
     -MMD), like an #include'd file; nothing if no dependency output is
     requested.  1.  */
  int32_t (*depend_on_file) (const char *path);

  /* Version 3.  Check api->version >= 3 before using it.  */

  /* Call the function that the reflection FN designates with ARGS and
     store the result in *OUT; 1 on success, 0 after a failure (message in
     last_error).  FN reflects a function (any constexpr or consteval
     function: a user's function found with lookup or passed in as an
     entity token, a static member function, a std::meta function), a
     function template (its template arguments are deduced from ARGS as
     for a call) or a function template specialization (substitute
     (template, {args...}) through invoke gives one: that is how explicit
     template arguments are given, e.g. extract<int>).  Not supported: a
     non-static member function, a constructor or destructor.
     Arguments: as for invoke; in addition an INFO argument where the
     parameter type is not std::meta::info is the value it reflects (as
     [: r :] gives it): r must reflect a value or an object (what
     reflect_constant and reflect_object give), a variable or an
     enumerator.  Where the parameter type is dependent (a template
     parameter, a pack) or the candidates of an overload set disagree, a
     reflection of a value or an object is passed as the value and any
     other reflection as the reflection.  So every argument can be a
     reflection (reflect_constant (42) for 42).
     Results: void -> NONE (the call is made); a reference -> INFO,
     reflect_object of the object it designates (which must have static
     storage duration); info -> INFO, bool -> BOOL, signed integer -> INT,
     unsigned -> UINT, floating -> DOUBLE; pointer to char -> STRING (the
     constant string it points to; NULL for a null pointer);
     string_view, u8string_view and std::string -> STRING;
     std::vector<info> -> ARRAY; std::meta::member_offset -> INT (bits)
     and std::source_location -> STRING as for invoke; any other
     structural type (an enumeration, a class, a pointer) -> INFO,
     reflect_constant of the value (extract gives it back); any other
     type (std::vector<int>, a class with private members, ...) is a
     failure.
     Failures: FN is not a function, no overload matches (deduction or
     conversion failed), the call is not a constant expression, the
     callee throws (the message is what () of a std::exception, otherwise
     "the function threw an exception").  invoke (name, ...) is the same
     code for std::meta::NAME, with the version-2 differences kept: an
     enumeration result is INT/UINT, and access_context::unchecked () is
     appended when nothing matches without it.  */
  int32_t (*invoke_info) (tin_info fn, const tin_value *args,
                          uint32_t nargs, tin_value *out);

  /* Lists of values (TIN_VALUE_LIST): any kinds, nested lists included.
     list_append copies V (a string is copied at once); list_at stores
     element I in *OUT (a string is owned by the compiler).  1, or 0
     after a failure (invalid handle, index out of range).

     Wire types.  A class T with
       constexpr std::tuple<E...> to_wire () const;
       static constexpr T from_wire (E...);
       static constexpr unsigned long long wire_check;
     (TIN_WIRE in <gtl/wire> writes them) crosses the
     boundary as a list: first the check value (UINT; 0 means unchecked),
     then one value per element of to_wire: bool BOOL, signed integer
     and enumeration INT, unsigned integer UINT, floating DOUBLE,
     std::meta::info INFO, std::string / std::string_view STRING,
     std::vector LIST of its elements, a wire type LIST.  The compiler
     evaluates to_wire to send a value and calls from_wire to receive
     one; a check value that differs (when neither is 0), a wrong number
     of elements or a wrong kind is a failure ("wire: S: check value 1
     does not match 2 (the members differ)").  Where they cross: a LIST
     argument of invoke / invoke_info for a parameter of a wire type; a
     result of a wire type is a LIST; std::meta::wire_token (v) in the
     argument of native_call is a value token that token_value reads;
     seq_append_value makes a value token from a LIST.  */
  tin_list (*list_new) (void);
  int32_t (*list_append) (tin_list l, const tin_value *v);
  uint32_t (*list_size) (tin_list l);
  int32_t (*list_at) (tin_list l, uint32_t i, tin_value *out);
  /* The value of the value token T (\(v)): INT, UINT, BOOL, DOUBLE, or
     LIST for a wire type; 0 for any other token.  */
  int32_t (*token_value) (tin_token t, tin_value *out);
  /* Append a value token of the type TYPE (a reflection of a type) with
     the value V: a wire type from a LIST (decoded at once: a mismatch is
     a failure here), an arithmetic or enumeration type from INT, UINT,
     BOOL or DOUBLE.  Injected, the token is a prvalue of TYPE.  */
  int32_t (*seq_append_value) (tin_seq s, tin_info type, const tin_value *v);
} tin_api;

/* The signature of a structured native function.  */
typedef tin_result tin_native_fn (const tin_api *api, tin_seq args,
                                  tin_seq *result);

#ifdef __cplusplus
}
#endif

#endif /* TOKEN_INJECTION_NATIVE_H */
