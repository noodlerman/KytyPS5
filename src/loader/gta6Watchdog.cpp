#include "loader/gta6Watchdog.h"

#include "common/hackNotice.h"
#include "common/logging/log.h"
#include "common/virtualMemory.h"
#include "loader/guestCode.h"
#include "loader/runtimeLinker.h"
#include "loader/systemContent.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fmt/format.h>
#include <string>

namespace Loader::Gta6Watchdog {
namespace {

// GTA VI (PPSA38500). Its hang watchdog and other fatal handlers end the process through
// stubs that store through a null pointer: mov dword ptr ds:0, imm32; then ret or int. The
// first signature seen was imm=0x4d8bd421 at eboot+0x8bd3a40; a second one stores 0 and
// raises int 0x41. Nothing legitimate writes to absolute address 0, so every such store is a
// deliberate crash. The emulator reports the write as a guest fault and stops. Under the
// emulator a shader can wait a minute for the driver to compile it (upstream KytyPS5 issue
// #2557), the flip-event queue times out, and the watchdog fires although nothing is actually
// hung. Turning the store into a return lets the game carry on; the stall itself is already
// logged by the pipeline stall notices.
constexpr std::string_view AbortStub = "c7 04 25 00 00 00 00 ?? ?? ?? ??";
constexpr size_t               StubSize = 11;

// GTA VI.
bool IsGta6() {
	static const bool gta6 = [] {
		std::string title;
		return SystemContentParamSfoGetString("TITLE_ID", &title) && title == "PPSA38500";
	}();
	return gta6;
}

// Replaces the stub at `site` with a return and padding.
bool Patch(uint64_t site) {
	std::array<uint8_t, StubSize> bytes {};
	bytes[0] = 0xc3; // ret
	std::fill(bytes.begin() + 1, bytes.end(), 0x90);
	std::array<uint8_t, StubSize> original {};
	std::memcpy(original.data(), reinterpret_cast<const void*>(site), original.size());
	// The main program's code stays writable for loader patches; no guest thread runs yet.
	std::memcpy(reinterpret_cast<void*>(site), bytes.data(), bytes.size());
	if (Common::VirtualMemory::FlushInstructionCache(site, bytes.size())) {
		return true;
	}
	std::memcpy(reinterpret_cast<void*>(site), original.data(), original.size());
	(void)Common::VirtualMemory::FlushInstructionCache(site, original.size());
	return false;
}

} // namespace

void Install(Program* program) {
	if (program == nullptr || !IsGta6() || program->file_name.filename() != "eboot.bin") {
		return;
	}
	const GuestCode::Pattern stub(AbortStub);
	const auto               sites   = GuestCode::Find(*program, stub, 4096);
	size_t                   patched = 0;
	uint64_t                 first   = 0;
	for (const auto site: sites) {
		if (Patch(site)) {
			if (first == 0) {
				first = site;
			}
			patched++;
		}
	}
	if (patched == 0) {
		Log::WriteToConsoleAndLog("GTA VI hang watchdog: no abort stub of a known build found\n");
		return;
	}
	Log::WriteToConsoleAndLog(fmt::format(
	    "[HACK] GTA VI hang watchdog: {} abort stub(s) turned into returns (first at eboot+0x{:x})\n",
	    patched, first - program->base_vaddr));
	Common::HackNotice::Report("GTA VI hang watchdog disabled", "game code", 0, first,
	                           "eboot.bin abort stubs");
}

} // namespace Loader::Gta6Watchdog
