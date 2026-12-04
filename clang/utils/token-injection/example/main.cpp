// The application: every native_call below runs a function of the macro
// library while this file is compiled.
#include <cstdio>
#include <meta>
#include <string_view>

#include "macros.h"

using std::meta::native_call;
using std::meta::queue_injection;

// Text interface, extern "C": the shader is read at compile time (CMake
// passes SHADER_PATH as a string literal).
consteval {
  auto Text = native_call(^^embed_file, ^^{ SHADER_PATH });
  queue_injection(^^{ constexpr char shader[] = \(Text); });
}

// Text interface, C++ linkage: getters from member names.
struct Point {
  int x, y, z;
  consteval { queue_injection(native_call(^^make_getters, ^^{ x y z })); }
};

// Structured interface: geo::Inner is not visible by its name inside Shape;
// the accessors name it through entity tokens.
namespace geo {
struct Inner {
  int a;
};
} // namespace geo

struct Shape {
  geo::Inner in;
  float w;
  consteval {
    queue_injection(native_call(^^make_accessors, ^^{ \(^^Shape) }));
  }
};

// The generated accessors, as text.
constexpr const char *shape_accessors =
    std::define_static_string(std::meta::display_string_of(
        native_call(^^make_accessors, ^^{ \(^^Shape) })));

// Version 2: read_text makes the shader a dependency of this file (-MD), so
// the build recompiles it when the shader changes.
consteval {
  auto Text = native_call(^^read_text, ^^{ SHADER_PATH });
  queue_injection(^^{ constexpr char shader_again[] = \(Text); });
}

// The typed C++ layer.
struct Sample {
  int id;
  double weight;
  consteval {
    queue_injection(native_call(^^describe_fields, ^^{ \(^^Sample) }));
  }
};

int main() {
  Point P{1, 2, 3};
  std::printf("%s", shader);
  std::printf("point: %d %d %d\n", P.get_x(), P.get_y(), P.get_z());

  Shape S{{7}, 1.5f};
  S.set_w(2.5f);
  S.set_in(geo::Inner{8});
  std::printf("shape: %d %g\n", S.get_in().a, S.get_w());
  std::printf("accessors: %s\n", shape_accessors);

  Sample Sm{4, 0.5};
  std::printf("fields (%d):", Sample::field_count);
  Sm.for_each_field([](const char *Name, auto V) {
    std::printf(" %s=%g", Name, static_cast<double>(V));
  });
  std::printf("\n");

  // What the output alone does not show.
  bool Ok = S.get_in().a == 8 && S.get_w() == 2.5f &&
            std::string_view(shader) == shader_again &&
            Sample::field_count == 2 &&
            std::string_view(Sample::field_names[0]) == "id" &&
            std::string_view(Sample::field_names[1]) == "weight";
  return Ok ? 0 : 1;
}
