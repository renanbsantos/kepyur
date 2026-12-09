// Which core a thread runs on. Android resets a thread's affinity whenever it moves the app between cpusets
// (seen on the vivo X200 Pro around the USB permission dialog), so a pin has to be re-applied, not set once.
#pragma once
#include <vector>

namespace kp {

// The cores a processing thread is kept on so that Android does not run it on a slow core (fpvDROID's
// keep_off_slow_cores): all but the slowest kind, by each core's cpu_capacity, else its top clock. Empty when
// the cores are all alike, fewer than two are faster, or nothing is readable (then the thread is left alone).
// A Galaxy Tab S9+ (Snapdragon 8 Gen 2): cores 3-7, off its three Cortex-A510s.
std::vector<int> fast_cores();
// Keep the calling thread on `cores`. False if the OS refused (or the list is empty).
bool keep_on_cores(const std::vector<int> &cores);

// The core with the highest cpufreq max frequency (the phone's X925), -1 if cpufreq is not readable.
// alone: whether no other core is as fast (a Quest 3S has four alike).
int fastest_core(bool *alone = nullptr);
// Pin the calling thread to `cpu` unless it already is pinned there alone. True when it changed the affinity.
bool keep_on_core(int cpu);
// The calling thread back on every core.
void any_core();

}  // namespace kp
