#include "graphics/shader/rectListShader.h"
#include "graphics/shader/shader.h"
#include "common/assert.h"
#include <cstdio>
#include <cstdlib>
#include <span>

namespace Libs::Graphics {
uint32_t ShaderPixelParameterMappedLocation(const ShaderPixelInputInfo&, uint32_t) { return 0; }
uint32_t ShaderPixelParameterLocation(const ShaderPixelInputInfo&, std::span<const uint32_t>, uint32_t) { return 0; }
bool     ShaderPixelParameterIsFlat(const ShaderPixelInputInfo&, uint32_t) { return false; }
}
namespace Common {
[[noreturn]] void DbgExitHandler(char const*, int, std::string_view) { std::abort(); }
[[noreturn]] void DbgExitIfHandler(char const*, char const*, int) { std::abort(); }
}

int main() {
    auto s = Libs::Graphics::BuildRectListShaders({}, 0);
    FILE* f = fopen("_tcs_dump.spv", "wb");
    fwrite(s.control.data(), 4, s.control.size(), f); fclose(f);
    f = fopen("_tes_dump.spv", "wb");
    fwrite(s.evaluation.data(), 4, s.evaluation.size(), f); fclose(f);
    printf("tcs=%zu tes=%zu\n", s.control.size(), s.evaluation.size());
    return 0;
}
