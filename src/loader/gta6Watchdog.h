#ifndef KYTY_LOADER_GTA6_WATCHDOG_H_
#define KYTY_LOADER_GTA6_WATCHDOG_H_

namespace Loader {
struct Program;
namespace Gta6Watchdog {

// For the game's main program, before its module initializers or threads run.
void Install(Program* program);

} // namespace Gta6Watchdog
} // namespace Loader

#endif /* KYTY_LOADER_GTA6_WATCHDOG_H_ */
