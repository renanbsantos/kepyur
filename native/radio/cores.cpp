#include "cores.h"

#ifndef __EMSCRIPTEN__
#include <sched.h>
#endif

#include <algorithm>
#include <cstdio>

#ifndef __EMSCRIPTEN__
#include <unistd.h>
#endif

namespace kp {

#ifdef __EMSCRIPTEN__
// a browser has no affinity calls and no cpufreq: every core alike, nothing pinned
int fastest_core(bool *alone) {
  if (alone) *alone = false;
  return -1;
}
bool keep_on_core(int) { return false; }
void any_core() {}
std::vector<int> fast_cores() { return {}; }
bool keep_on_cores(const std::vector<int> &) { return false; }
#else
std::vector<int> fast_cores() {
  const auto read = [](int c, const char *leaf) {
    char path[96];
    std::snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/%s", c, leaf);
    long v = -1;
    if (FILE *f = std::fopen(path, "r")) {
      if (std::fscanf(f, "%ld", &v) != 1) v = -1;
      std::fclose(f);
    }
    return v;
  };
  const int n = static_cast<int>(sysconf(_SC_NPROCESSORS_CONF));
  if (n <= 0) return {};
  std::vector<long> cap(n, -1);
  bool all = false;
  for (const char *leaf : {"cpu_capacity", "cpufreq/cpuinfo_max_freq"}) {
    all = true;
    for (int c = 0; c < n && all; c++) all = (cap[c] = read(c, leaf)) > 0;
    if (all) break;
  }
  if (!all) return {};
  const long slowest = *std::min_element(cap.begin(), cap.end());
  std::vector<int> out;
  for (int c = 0; c < n; c++)
    if (cap[c] > slowest) out.push_back(c);
  if (out.size() < 2) out.clear();
  return out;
}

bool keep_on_cores(const std::vector<int> &cores) {
  if (cores.empty()) return false;
  cpu_set_t set;
  CPU_ZERO(&set);
  for (int c : cores) CPU_SET(c, &set);
  return sched_setaffinity(0, sizeof set, &set) == 0;
}

int fastest_core(bool *alone) {
  int best = -1, as_fast = 0;
  long best_khz = -1;
  for (int c = 0; c < CPU_SETSIZE; c++) {
    char path[96];
    std::snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", c);
    FILE *f = std::fopen(path, "r");
    if (!f) continue;
    long khz = 0;
    if (std::fscanf(f, "%ld", &khz) == 1) {
      if (khz > best_khz) best_khz = khz, best = c, as_fast = 0;
      as_fast += khz == best_khz;
    }
    std::fclose(f);
  }
  if (alone) *alone = as_fast == 1;
  return best;
}

bool keep_on_core(int cpu) {
  if (cpu < 0) return false;
  cpu_set_t now;
  if (sched_getaffinity(0, sizeof now, &now) == 0 && CPU_COUNT(&now) == 1 && CPU_ISSET(cpu, &now)) return false;
  cpu_set_t want;
  CPU_ZERO(&want);
  CPU_SET(cpu, &want);
  return sched_setaffinity(0, sizeof want, &want) == 0;
}

void any_core() {
  cpu_set_t all;
  CPU_ZERO(&all);
  for (int c = 0; c < CPU_SETSIZE; c++) CPU_SET(c, &all);
  sched_setaffinity(0, sizeof all, &all);
}
#endif

}  // namespace kp
