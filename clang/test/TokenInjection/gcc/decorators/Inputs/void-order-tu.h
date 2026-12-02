// Shared by void-order-tu.C and void-order-tu2.cc.
#include <meta>
#include <functional>

consteval void hashable_fin(std::meta::info cls) {
  std::meta::queue_injection(^^{
    template <> struct std::hash<\(cls)> {
      std::size_t operator()(const \(cls)& b) const { return std::size_t(b.v) * 10 + 1; }
    };
  });
}
consteval std::meta::decorator_result hashable(std::meta::info) { return std::meta::on_finalize(^^hashable_fin); }
template <class T> @hashable struct Box { T v; };

// Not completed by its parameter (a reference): only by std::hash<Box<T>>.
template <class T> inline std::size_t hash_of(const Box<T>& b) { return std::hash<Box<T>>{}(b); }

std::size_t tu2(const Box<long>&);
