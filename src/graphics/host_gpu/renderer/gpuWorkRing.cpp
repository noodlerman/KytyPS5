#include "graphics/host_gpu/renderer/gpuWorkRing.h"

#include "common/logging/log.h"

#include <array>
#include <atomic>
#include <cinttypes>
#include <cstdio>

namespace Libs::Graphics {

namespace {

struct Entry {
	uint64_t    shader = 0;
	uint64_t    aux    = 0;
	uint64_t    detail = 0;
	uint32_t    kind   = 0;
	uint32_t    pad    = 0;
};

constexpr size_t                          Capacity = 256;
std::array<Entry, Capacity>                g_entries {};
std::atomic<uint64_t>                      g_head {0};

const char* KindName(uint32_t kind) {
	switch (static_cast<GpuWorkKind>(kind)) {
		case GpuWorkKind::Dispatch:         return "dispatch";
		case GpuWorkKind::IndirectDispatch: return "indirect dispatch";
		case GpuWorkKind::Draw:             return "draw";
		default:                            return "?";
	}
}

} // namespace

void NoteGpuWork(GpuWorkKind kind, uint64_t shader, uint64_t aux, uint64_t detail) {
	const auto slot = g_head.fetch_add(1, std::memory_order_relaxed) % Capacity;
	g_entries[slot] = Entry {.shader = shader, .aux = aux, .detail = detail,
	                         .kind   = static_cast<uint32_t>(kind)};
}

void DumpGpuWorkRing(const char* reason) {
	const auto head = g_head.load(std::memory_order_acquire);
	const auto have = head < Capacity ? head : Capacity;
	LOGF("GPU work ring (%" PRIu64 " recorded, dumping last %zu) after %s:\n", head, have,
	     reason);
	// Also write straight to a file: on device loss the process dies before stdio flushes,
	// which used to lose the whole dump.
	if (FILE* file = std::fopen("gpu_work_ring.txt", "w")) {
		std::fprintf(file, "GPU work ring (%" PRIu64 " recorded) after %s:\n", head, reason);
		for (size_t i = have; i > 0; i--) {
			const auto& entry = g_entries[(head - i) % Capacity];
			std::fprintf(file, "  [%c] shader=0x%016" PRIx64 " aux=0x%016" PRIx64
			                    " detail=0x%016" PRIx64 "\n",
			             KindName(entry.kind)[0], entry.shader, entry.aux, entry.detail);
		}
		std::fclose(file);
	}
	for (size_t i = have; i > 0; i--) {
		const auto& entry = g_entries[(head - i) % Capacity];
		LOGF("  [%c] shader=0x%016" PRIx64 " aux=0x%016" PRIx64 " detail=0x%016" PRIx64 "\n",
		     KindName(entry.kind)[0], entry.shader, entry.aux, entry.detail);
	}
}

} // namespace Libs::Graphics
