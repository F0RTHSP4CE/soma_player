#pragma once
#include <cstddef>
#include <cstdint>
constexpr int ESP_OK = 0, ESP_FAIL = -1, ESP_ERR_INVALID_ARG = 258;
constexpr int TIMER_GROUP_0 = 0, TIMER_0 = 0, LEDC_CHANNEL_0 = 0, LEDC_CHANNEL_1 = 1;
constexpr int LEDC_TIMER_0 = 0, LEDC_TIMER_8_BIT = 8, LEDC_LOW_SPEED_MODE = 0;
using ledc_timer_bit_t = int;
struct pwm_audio_config_t {
  int tg_num, timer_num, gpio_num_left, gpio_num_right;
  int ledc_channel_left, ledc_channel_right, ledc_timer_sel, duty_resolution;
  uint32_t ringbuf_len;
};
const char *esp_err_to_name(int);
int pwm_audio_init(const pwm_audio_config_t *);
int pwm_audio_start();
int pwm_audio_stop();
int pwm_audio_set_param(int, ledc_timer_bit_t, int);
int pwm_audio_write(uint8_t *, size_t, size_t *, int);
int ledc_set_duty(int, int, int);
int ledc_update_duty(int, int);
