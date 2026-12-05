#pragma once

#include <cstdint>

namespace Libs::Graphics {

// Ring of the last GPU work items recorded (draws and compute dispatches) so a device
// loss or queue-submit failure can name the shaders that were in flight. `shader` is the
// guest shader code address (cs_regs/vs_regs data_addr); `aux` packs the work dimensions
// or a secondary shader address depending on the kind.
enum class GpuWorkKind : uint32_t {
	Dispatch        = 1,
	IndirectDispatch = 2,
	Draw            = 3,
};

void NoteGpuWork(GpuWorkKind kind, uint64_t shader, uint64_t aux, uint64_t detail = 0);
void DumpGpuWorkRing(const char* reason);

} // namespace Libs::Graphics
