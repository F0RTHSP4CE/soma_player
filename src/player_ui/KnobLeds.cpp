#include "KnobLeds.h"
#include <Arduino.h>

extern "C" { volatile KnobLedStatus knobLedStatus = {}; }
namespace {
constexpr uint32_t kDmaFlags = DMA_LIFCR_CFEIF2 | DMA_LIFCR_CDMEIF2 |
    DMA_LIFCR_CTEIF2 | DMA_LIFCR_CHTIF2 | DMA_LIFCR_CTCIF2;
constexpr uint32_t kDmaErrors = DMA_LISR_FEIF2 | DMA_LISR_DMEIF2 | DMA_LISR_TEIF2;
}

bool KnobLeds::begin() {
  // PC7 = TIM3_CH2 (AF2). TIM3_UP = DMA1 stream 2, channel 5 (RM0033).
  // SPI3 artwork reads and USART2 use polling/interrupts, not this DMA stream.
  knobLedStatus.magic = 0x534C4544;
  __HAL_RCC_GPIOC_CLK_ENABLE(); __HAL_RCC_TIM3_CLK_ENABLE(); __HAL_RCC_DMA1_CLK_ENABLE();
  if (DMA1_Stream2->CR & DMA_SxCR_EN) return false;
  __HAL_RCC_TIM3_FORCE_RESET(); __HAL_RCC_TIM3_RELEASE_RESET();
  const uint32_t clock = HAL_RCC_GetPCLK1Freq() * ((RCC->CFGR & RCC_CFGR_PPRE1) ? 2U : 1U);
  const uint32_t ticks = clock / 800000;
  if (ticks < 10 || ticks > 65535 || clock % 800000) return false;
  zero_ = clock / 2500000;  // 0 bit: 400 ns high.
  one_ = clock / 1250000;   // 1 bit: 800 ns high.
  TIM3->CR1 = TIM_CR1_ARPE;
  TIM3->PSC = 0; TIM3->ARR = ticks - 1;
  TIM3->CCMR1 = TIM_CCMR1_OC2M_1 | TIM_CCMR1_OC2M_2 | TIM_CCMR1_OC2PE;
  TIM3->CCER = TIM_CCER_CC2E;
  TIM3->CCR2 = 0; TIM3->EGR = TIM_EGR_UG; TIM3->SR = 0;
  GPIO_InitTypeDef pin = {};
  pin.Pin = GPIO_PIN_7; pin.Mode = GPIO_MODE_AF_PP; pin.Pull = GPIO_NOPULL;
  pin.Speed = GPIO_SPEED_FREQ_VERY_HIGH; pin.Alternate = GPIO_AF2_TIM3;
  HAL_GPIO_Init(GPIOC, &pin);
  TIM3->CR1 |= TIM_CR1_CEN;
  DMA1_Stream2->CR = DMA_CHANNEL_5 | DMA_SxCR_DIR_0 | DMA_SxCR_MINC |
      DMA_SxCR_PSIZE_0 | DMA_SxCR_MSIZE_0 | DMA_SxCR_PL_1;
  DMA1_Stream2->FCR = 0;  // Direct mode, halfword memory/peripheral transfers.
  DMA1_Stream2->PAR = reinterpret_cast<uint32_t>(&TIM3->CCR2);
  DMA1->LIFCR = kDmaFlags;
  ready_ = true; knobLedStatus.ready = 1;
  knobLedStatus.timerHz = clock; knobLedStatus.periodTicks = ticks;
  lastTick_ = millis(); lastFrame_ = lastTick_ - 30;
  update(lastTick_);
  return true;
}

void KnobLeds::update(uint32_t now) {
  if (!ready_) return;
  phaseMs_ = (phaseMs_ + (now - lastTick_) % knobled::kCycleMs) % knobled::kCycleMs;
  lastTick_ = now;
  const uint32_t flags = DMA1->LISR;
  if (flags & kDmaErrors) {
    ++knobLedStatus.errors; knobLedStatus.ready = 0; ready_ = false;
    TIM3->DIER = 0; TIM3->CR1 &= ~TIM_CR1_CEN;
    DMA1_Stream2->CR &= ~DMA_SxCR_EN;
    TIM3->CCR2 = 0; TIM3->EGR = TIM_EGR_UG;
    return;
  }
  if (flags & DMA_LISR_TCIF2) {
    DMA1->LIFCR = kDmaFlags; ++knobLedStatus.completed;
  }
  if (now - lastFrame_ < 30 || (DMA1_Stream2->CR & DMA_SxCR_EN)) return;
  const auto frame = knobled::compose(state_, phaseMs_);
  knobLedStatus.mode = uint32_t(knobled::modeFor(state_));
  bool same = knobLedStatus.frames != 0;
  for (unsigned i = 0; i < knobled::kCount; ++i)
    if (knobled::packed(frame.pixels[i]) != knobled::packed(displayed_.pixels[i])) same = false;
  if (same) return;
  knobled::encode(frame, zero_, one_, slots_);
  // Start with a low period so register setup cannot stretch the first data
  // pulse. Each update activates the preload, then DMA preloads the next duty.
  // Trailing zero periods latch the LEDs and leave PC7 low between frames.
  TIM3->DIER = 0; TIM3->CR1 &= ~TIM_CR1_CEN;
  TIM3->CCR2 = 0; TIM3->EGR = TIM_EGR_UG;
  TIM3->CCR2 = slots_[0]; TIM3->SR = 0;
  DMA1->LIFCR = kDmaFlags;
  DMA1_Stream2->M0AR = reinterpret_cast<uint32_t>(slots_ + 1);
  DMA1_Stream2->NDTR = knobled::kSlots - 1;
  __DMB(); DMA1_Stream2->CR |= DMA_SxCR_EN;
  TIM3->DIER = TIM_DIER_UDE; TIM3->CR1 |= TIM_CR1_CEN;
  lastFrame_ = now;
  displayed_ = frame;
  for (unsigned i = 0; i < knobled::kCount; ++i) knobLedStatus.pixels[i] = knobled::packed(frame.pixels[i]);
  knobLedStatus.rgb = knobLedStatus.pixels[0]; knobLedStatus.lastFrameMs = now; ++knobLedStatus.frames;
}
