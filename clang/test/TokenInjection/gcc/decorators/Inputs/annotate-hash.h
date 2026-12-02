// Shared by annotate-hash.C, annotate-hash-tu.C and annotate-hash-tu2.cc:
// one generic constrained partial specialization of std::hash, keyed on an
// annotation; the per-instantiation decorator only changes its own class
// (std::meta::annotate, a hidden friend).
#include <meta>
#include <functional>

struct hash_tag {};

consteval bool has_annotation(std::meta::info r, std::meta::info type) {
  return !std::meta::annotations_of_with_type(r, type).empty();
}

// ADL only (inside std::hash<T>, plain hash(x) would find the
// injected-class-name).
namespace detail {
  template <class T> std::size_t adl_hash(const T& x) { return hash(x); }
}

template <class T> requires (has_annotation(^^T, ^^hash_tag))
struct std::hash<T> {
  std::size_t operator()(const T& x) const { return detail::adl_hash(x); }
};

// The decorator runs on each specialization while it is open: it annotates
// it and adds the hidden friend at once.
consteval std::meta::decorator_result hashable(std::meta::info cls) {
  std::meta::annotate(cls, std::meta::reflect_constant(hash_tag{}));
  std::meta::queue_injection(cls, ^^{
    friend std::size_t hash(const \(cls)& b) { return std::size_t(b.v) * 10 + b.w + 1; }
  });
  return std::meta::keep();
}

template <class T> @hashable struct Box {
  T v;
  int w;
  bool operator==(const Box&) const = default;
};

std::size_t tu2(const Box<long>&);
