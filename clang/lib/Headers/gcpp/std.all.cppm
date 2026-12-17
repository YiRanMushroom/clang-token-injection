//===--- std.all.cppm - module std.all ------------------------------------===//
//
// Token-injection support library.
//
//===----------------------------------------------------------------------===//
//
// import std.all; (recon/spec/behavior.md 5.5): the whole standard library and
// everything the implementation adds to it, in one import. The export list is
// not written here: the consteval block at the end walks the global namespace
// and std in the build that compiles this file, so the module always matches
// the standard library, its version and the options in use.
//
// Shipped as a source in <prefix>/share/gcpp and compiled in the user's build
// (CMake: gcpp::std_all).
//
//===----------------------------------------------------------------------===//

module;

// Every standard header, the C ones too, then <meta>.
// A library warns about its deprecated headers with #warning.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-W#warnings"
#if __has_include(<algorithm>)
#  include <algorithm>
#endif
#if __has_include(<any>)
#  include <any>
#endif
#if __has_include(<array>)
#  include <array>
#endif
#if __has_include(<atomic>)
#  include <atomic>
#endif
#if __has_include(<barrier>)
#  include <barrier>
#endif
#if __has_include(<bit>)
#  include <bit>
#endif
#if __has_include(<bitset>)
#  include <bitset>
#endif
#if __has_include(<charconv>)
#  include <charconv>
#endif
#if __has_include(<chrono>)
#  include <chrono>
#endif
#if __has_include(<codecvt>)
#  include <codecvt>
#endif
#if __has_include(<compare>)
#  include <compare>
#endif
#if __has_include(<complex>)
#  include <complex>
#endif
#if __has_include(<concepts>)
#  include <concepts>
#endif
#if __has_include(<condition_variable>)
#  include <condition_variable>
#endif
#if __has_include(<contracts>)
#  include <contracts>
#endif
#if __has_include(<coroutine>)
#  include <coroutine>
#endif
#if __has_include(<debugging>)
#  include <debugging>
#endif
#if __has_include(<deque>)
#  include <deque>
#endif
#if __has_include(<exception>)
#  include <exception>
#endif
#if __has_include(<execution>)
#  include <execution>
#endif
#if __has_include(<expected>)
#  include <expected>
#endif
#if __has_include(<filesystem>)
#  include <filesystem>
#endif
#if __has_include(<flat_map>)
#  include <flat_map>
#endif
#if __has_include(<flat_set>)
#  include <flat_set>
#endif
#if __has_include(<format>)
#  include <format>
#endif
#if __has_include(<forward_list>)
#  include <forward_list>
#endif
#if __has_include(<fstream>)
#  include <fstream>
#endif
#if __has_include(<functional>)
#  include <functional>
#endif
#if __has_include(<future>)
#  include <future>
#endif
#if __has_include(<generator>)
#  include <generator>
#endif
#if __has_include(<hazard_pointer>)
#  include <hazard_pointer>
#endif
#if __has_include(<hive>)
#  include <hive>
#endif
#if __has_include(<initializer_list>)
#  include <initializer_list>
#endif
#if __has_include(<inplace_vector>)
#  include <inplace_vector>
#endif
#if __has_include(<iomanip>)
#  include <iomanip>
#endif
#if __has_include(<ios>)
#  include <ios>
#endif
#if __has_include(<iosfwd>)
#  include <iosfwd>
#endif
#if __has_include(<iostream>)
#  include <iostream>
#endif
#if __has_include(<istream>)
#  include <istream>
#endif
#if __has_include(<iterator>)
#  include <iterator>
#endif
#if __has_include(<latch>)
#  include <latch>
#endif
#if __has_include(<limits>)
#  include <limits>
#endif
#if __has_include(<linalg>)
#  include <linalg>
#endif
#if __has_include(<list>)
#  include <list>
#endif
#if __has_include(<locale>)
#  include <locale>
#endif
#if __has_include(<map>)
#  include <map>
#endif
#if __has_include(<mdspan>)
#  include <mdspan>
#endif
#if __has_include(<memory>)
#  include <memory>
#endif
#if __has_include(<memory_resource>)
#  include <memory_resource>
#endif
#if __has_include(<mutex>)
#  include <mutex>
#endif
#if __has_include(<new>)
#  include <new>
#endif
#if __has_include(<numbers>)
#  include <numbers>
#endif
#if __has_include(<numeric>)
#  include <numeric>
#endif
#if __has_include(<optional>)
#  include <optional>
#endif
#if __has_include(<ostream>)
#  include <ostream>
#endif
#if __has_include(<print>)
#  include <print>
#endif
#if __has_include(<queue>)
#  include <queue>
#endif
#if __has_include(<random>)
#  include <random>
#endif
#if __has_include(<ranges>)
#  include <ranges>
#endif
#if __has_include(<ratio>)
#  include <ratio>
#endif
#if __has_include(<rcu>)
#  include <rcu>
#endif
#if __has_include(<regex>)
#  include <regex>
#endif
#if __has_include(<scoped_allocator>)
#  include <scoped_allocator>
#endif
#if __has_include(<semaphore>)
#  include <semaphore>
#endif
#if __has_include(<set>)
#  include <set>
#endif
#if __has_include(<shared_mutex>)
#  include <shared_mutex>
#endif
// libstdc++'s <simd> does not compile with Clang (its own module std leaves
// it out as well).
#if __has_include(<simd>) && !defined(__GLIBCXX__)
#  include <simd>
#endif
#if __has_include(<source_location>)
#  include <source_location>
#endif
#if __has_include(<span>)
#  include <span>
#endif
#if __has_include(<spanstream>)
#  include <spanstream>
#endif
#if __has_include(<sstream>)
#  include <sstream>
#endif
#if __has_include(<stack>)
#  include <stack>
#endif
#if __has_include(<stacktrace>)
#  include <stacktrace>
#endif
#if __has_include(<stdexcept>)
#  include <stdexcept>
#endif
#if __has_include(<stdfloat>)
#  include <stdfloat>
#endif
#if __has_include(<stop_token>)
#  include <stop_token>
#endif
#if __has_include(<streambuf>)
#  include <streambuf>
#endif
#if __has_include(<string>)
#  include <string>
#endif
#if __has_include(<string_view>)
#  include <string_view>
#endif
#if __has_include(<strstream>)
#  include <strstream>
#endif
#if __has_include(<syncstream>)
#  include <syncstream>
#endif
#if __has_include(<system_error>)
#  include <system_error>
#endif
#if __has_include(<text_encoding>)
#  include <text_encoding>
#endif
#if __has_include(<thread>)
#  include <thread>
#endif
#if __has_include(<tuple>)
#  include <tuple>
#endif
#if __has_include(<type_traits>)
#  include <type_traits>
#endif
#if __has_include(<typeindex>)
#  include <typeindex>
#endif
#if __has_include(<typeinfo>)
#  include <typeinfo>
#endif
#if __has_include(<unordered_map>)
#  include <unordered_map>
#endif
#if __has_include(<unordered_set>)
#  include <unordered_set>
#endif
#if __has_include(<utility>)
#  include <utility>
#endif
#if __has_include(<valarray>)
#  include <valarray>
#endif
#if __has_include(<variant>)
#  include <variant>
#endif
#if __has_include(<vector>)
#  include <vector>
#endif
#if __has_include(<version>)
#  include <version>
#endif
#if __has_include(<cassert>)
#  include <cassert>
#endif
#if __has_include(<cctype>)
#  include <cctype>
#endif
#if __has_include(<cerrno>)
#  include <cerrno>
#endif
#if __has_include(<cfenv>)
#  include <cfenv>
#endif
#if __has_include(<cfloat>)
#  include <cfloat>
#endif
#if __has_include(<cinttypes>)
#  include <cinttypes>
#endif
#if __has_include(<climits>)
#  include <climits>
#endif
#if __has_include(<clocale>)
#  include <clocale>
#endif
#if __has_include(<cmath>)
#  include <cmath>
#endif
#if __has_include(<csetjmp>)
#  include <csetjmp>
#endif
#if __has_include(<csignal>)
#  include <csignal>
#endif
#if __has_include(<cstdarg>)
#  include <cstdarg>
#endif
#if __has_include(<cstddef>)
#  include <cstddef>
#endif
#if __has_include(<cstdint>)
#  include <cstdint>
#endif
#if __has_include(<cstdio>)
#  include <cstdio>
#endif
#if __has_include(<cstdlib>)
#  include <cstdlib>
#endif
#if __has_include(<cstring>)
#  include <cstring>
#endif
#if __has_include(<ctime>)
#  include <ctime>
#endif
#if __has_include(<cuchar>)
#  include <cuchar>
#endif
#if __has_include(<cwchar>)
#  include <cwchar>
#endif
#if __has_include(<cwctype>)
#  include <cwctype>
#endif
#if __has_include(<assert.h>)
#  include <assert.h>
#endif
#if __has_include(<ctype.h>)
#  include <ctype.h>
#endif
#if __has_include(<errno.h>)
#  include <errno.h>
#endif
#if __has_include(<fenv.h>)
#  include <fenv.h>
#endif
#if __has_include(<float.h>)
#  include <float.h>
#endif
#if __has_include(<inttypes.h>)
#  include <inttypes.h>
#endif
#if __has_include(<limits.h>)
#  include <limits.h>
#endif
#if __has_include(<locale.h>)
#  include <locale.h>
#endif
#if __has_include(<math.h>)
#  include <math.h>
#endif
#if __has_include(<setjmp.h>)
#  include <setjmp.h>
#endif
#if __has_include(<signal.h>)
#  include <signal.h>
#endif
#if __has_include(<stdarg.h>)
#  include <stdarg.h>
#endif
#if __has_include(<stddef.h>)
#  include <stddef.h>
#endif
#if __has_include(<stdint.h>)
#  include <stdint.h>
#endif
#if __has_include(<stdio.h>)
#  include <stdio.h>
#endif
#if __has_include(<stdlib.h>)
#  include <stdlib.h>
#endif
#if __has_include(<string.h>)
#  include <string.h>
#endif
#if __has_include(<time.h>)
#  include <time.h>
#endif
#if __has_include(<uchar.h>)
#  include <uchar.h>
#endif
#if __has_include(<wchar.h>)
#  include <wchar.h>
#endif
#if __has_include(<wctype.h>)
#  include <wctype.h>
#endif
#if __has_include(<stdatomic.h>)
#  include <stdatomic.h>
#endif
#if __has_include(<stdbit.h>)
#  include <stdbit.h>
#endif
#if __has_include(<stdckdint.h>)
#  include <stdckdint.h>
#endif
#pragma clang diagnostic pop
#include <meta>

// The name is one the implementation may use.
#pragma clang diagnostic ignored "-Wreserved-module-identifier"
export module std.all;

namespace __std_all {
using namespace std::meta;

/// A reserved identifier: _ and an upper-case letter first, or __ anywhere; in
/// the global namespace any name that starts with _. The standard names
/// _Exit.
consteval bool reserved(std::string_view n, bool global = false) {
  if (n == "_Exit")
    return false;
  return n.contains("__") || (global && n.starts_with('_')) ||
         (n.size() > 1 && n[0] == '_' && n[1] >= 'A' && n[1] <= 'Z');
}

template <class T> consteval void sort_unique(std::vector<T> &v) {
  std::ranges::sort(v);
  v.erase(std::ranges::unique(v).begin(), v.end());
}

/// What a namespace gives: its own members, the names it has through
/// using-declarations, and those of the inline namespaces in it.
struct contents {
  std::vector<std::string_view> names;    // identifiers
  std::vector<operators> operator_names;  // operator functions
  std::vector<std::string_view> suffixes; // literal operators
  std::vector<info> nested;               // namespaces to walk as members
  std::vector<info> aliases;              // namespace aliases
  std::vector<std::string_view> written;  // other names of using-declarations
  std::vector<std::string_view> using_enums; // using enum E, as written
};

struct walker {
  std::vector<info> walked;

  /// A name of a namespace: the function, variable, type, template or macro
  /// m (members_of gives macro declarations, behavior.md 5.4a).
  consteval void add(info m, contents &c, bool global) {
    if (has_internal_linkage(m))
      return; // cannot be exported
    if (is_literal_operator(m) || is_literal_operator_template(m))
      c.suffixes.push_back(identifier_of(m));
    else if (has_identifier(m)) {
      if (std::string_view n = identifier_of(m); !reserved(n, global))
        c.names.push_back(n);
    } else if (is_operator_function(m) || is_operator_function_template(m))
      c.operator_names.push_back(operator_of(m));
  }

  /// The name a using-declaration brings in (std::strlen,
  /// std::execution::par): its identifier; an operator or a literal operator
  /// has none (spec 5.4a), and is written as its display string writes it
  /// (using a::operator==). A using enum brings in the enumerators: it is
  /// written again as it is (using enum E), in the same namespace.
  consteval void add_using(info m, contents &c, bool global) {
    if (has_identifier(m)) {
      if (!reserved(identifier_of(m), global))
        c.names.push_back(identifier_of(m));
      return;
    }
    std::string_view s = display_string_of(m);
    if (s.starts_with("using enum ")) {
      c.using_enums.push_back(s);
      return;
    }
    c.written.push_back(s.substr(s.rfind("::") + 2));
  }

  consteval void collect(info ns, contents &c, bool global) {
    for (info m : members_of(ns, access_context::unchecked())) {
      if (is_namespace_alias(m)) {
        if (!reserved(identifier_of(m), global))
          c.aliases.push_back(m);
        continue;
      }
      if (is_namespace(m)) {
        if (!has_identifier(m))
          continue;
        if (is_inline(m))
          collect(m, c, global);
        if (!reserved(identifier_of(m), global))
          c.nested.push_back(m);
        continue;
      }
      if (is_using_declaration(m))
        add_using(m, c, global);
      else
        add(m, c, global);
    }
  }

  /// Exports what ns gives; `path` names ns (empty for the global namespace).
  consteval void walk(info ns, token_sequence path) {
    contents c;
    collect(ns, c, ns == ^^::);
    sort_unique(c.names);
    sort_unique(c.operator_names);
    sort_unique(c.suffixes);
    sort_unique(c.written);
    for (std::string_view n : c.names)
      queue_injection(^^{ using \(path)::\(id(n)); });
    for (operators o : c.operator_names)
      queue_injection(^^{ using \(path)::operator \(tokenize(symbol_of(o))); });
    for (std::string_view s : c.suffixes)
      queue_injection(^^{ using \(path)::\(tokenize("operator\"\"" + std::string(s))); });
    for (std::string_view w : c.written)
      queue_injection(^^{ using \(path)::\(tokenize(std::string(w))); });
    for (std::string_view u : c.using_enums)
      queue_injection(^^{ \(tokenize(std::string(u))); });
    for (info a : c.aliases)
      queue_injection(^^{ namespace \(id(identifier_of(a))) = \(dealias(a)); });
    for (info n : c.nested) {
      if (std::ranges::contains(walked, n))
        continue;
      walked.push_back(n);
      token_sequence name = ^^{ \(id(identifier_of(n))) };
      if (is_inline(n))
        queue_injection(^^{ inline });
      queue_injection(^^{ namespace \(name) });
      queue_injection(tokenize("{"));
      walk(n, ^^{ \(path)::\(name) });
      queue_injection(tokenize("}"));
    }
  }
};

consteval void export_all() {
  queue_injection(tokenize("export {"));
  walker().walk(^^::, ^^{});
  queue_injection(tokenize("}"));
}
} // namespace __std_all

consteval { __std_all::export_all(); }

// The using-directive the standard puts in std::chrono: `using namespace
// std::chrono;` gives the literals.
export namespace std::chrono {
using namespace std::literals::chrono_literals;
} // namespace std::chrono
