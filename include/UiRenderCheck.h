#pragma once
#include <cstdint>
struct UiRenderCheckStep { uint32_t mask, blits, layouts, covers, bars, pixels; };
struct UiRenderCheckResult {
  uint32_t magic, version, status, completed, failedMask;
  UiRenderCheckStep steps[14];
};
static_assert(sizeof(UiRenderCheckResult) == 356, "SWD render check layout");
