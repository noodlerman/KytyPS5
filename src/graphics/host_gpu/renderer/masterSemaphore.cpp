#include "graphics/host_gpu/renderer/masterSemaphore.h"

#include "common/assert.h"
#include "common/debugCounters.h"
#include "graphics/host_gpu/graphicContext.h"
#include "graphics/host_gpu/renderer/gpuWorkRing.h"

#include <chrono>

namespace Libs::Graphics {

MasterSemaphore::MasterSemaphore(GraphicContext& graphics): m_graphics(graphics) {
	vk::SemaphoreTypeCreateInfo type_info {};
	type_info.semaphoreType = vk::SemaphoreType::eTimeline;
	type_info.initialValue  = 0;

	vk::SemaphoreCreateInfo create_info {};
	create_info.pNext = &type_info;

	const auto result = m_graphics.device.createSemaphore(&create_info, nullptr, &m_semaphore);
	EXIT_NOT_IMPLEMENTED(result != vk::Result::eSuccess || m_semaphore == nullptr);
}

MasterSemaphore::~MasterSemaphore() {
	m_graphics.device.destroySemaphore(m_semaphore, nullptr);
}

void MasterSemaphore::Refresh() {
	uint64_t   counter = 0;
	const auto result  = m_graphics.device.getSemaphoreCounterValue(m_semaphore, &counter);
	EXIT_NOT_IMPLEMENTED(result != vk::Result::eSuccess);

	auto known = m_gpu_tick.load(std::memory_order_acquire);
	while (known < counter &&
	       !m_gpu_tick.compare_exchange_weak(known, counter, std::memory_order_release,
	                                         std::memory_order_relaxed)) {
	}
}

void MasterSemaphore::Wait(uint64_t tick) {
	if (IsFree(tick)) {
		return;
	}
	Refresh();
	if (IsFree(tick)) {
		return;
	}

	vk::SemaphoreWaitInfo wait_info {};
	wait_info.semaphoreCount = 1;
	wait_info.pSemaphores    = &m_semaphore;
	wait_info.pValues        = &tick;

	Common::DebugCounters::ScopedTimer timer(Common::DebugCounters::Counter::GpuWaits,
	                                         Common::DebugCounters::Counter::GpuWaitNs);
	// Wait in slices: a wedged GPU never reaches the tick, and a bounded wait lets a stalled
	// wait dump the recorded work ring instead of blocking silently forever. Driver pipeline
	// compiles can legitimately keep the GPU busy for ~45 s, so the dump threshold sits well
	// above that.
	const auto begin      = std::chrono::steady_clock::now();
	auto       next_dump  = begin + std::chrono::seconds(120);
	for (;;) {
		const auto result =
		    m_graphics.device.waitSemaphores(&wait_info, 5'000'000'000ull);
		if (result == vk::Result::eErrorDeviceLost) {
			DumpGpuWorkRing("device lost in semaphore wait");
		}
		EXIT_NOT_IMPLEMENTED(result != vk::Result::eSuccess &&
		                      result != vk::Result::eTimeout);
		if (result == vk::Result::eSuccess) {
			break;
		}
		Refresh();
		if (IsFree(tick)) {
			break;
		}
		const auto now = std::chrono::steady_clock::now();
		if (now >= next_dump) {
			next_dump = now + std::chrono::seconds(120);
			DumpGpuWorkRing("gpu semaphore wait stalled");
		}
	}
	Refresh();
}

} // namespace Libs::Graphics
