#pragma once
#include <cstdint>

// Fixed-width RAM layout for readout over SWD; see scripts/read_display_bench.py.
struct DisplayBenchMetric { uint32_t minCycles, maxCycles, totalCycles; };
struct DisplayBenchBackend {
  uint32_t panelId, ready;
  DisplayBenchMetric metrics[8];
};
struct DisplayBenchResults {
  uint32_t magic, version, status, stage, hclk, repeats, elapsedMs, reserved;
  DisplayBenchBackend backends[2];  // GPIO, FSMC; identical rendering workloads.
};
static_assert(sizeof(DisplayBenchResults) == 240, "Keep SWD result layout stable");
