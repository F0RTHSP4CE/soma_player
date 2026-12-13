# Espressif PWM audio driver

Vendored from Espressif's ESP-IoT-Solution `components/audio/pwm_audio`. See [UPSTREAM](UPSTREAM) for the pinned commit and [LICENSE](LICENSE) for Apache-2.0 terms. Original source copyright/SPDX headers are retained.

The C source and header are copied unmodified. The local `library.json` packages them for Arduino/PlatformIO and supplies the version macros normally provided by the upstream CMake component tooling, plus an explicit ESP-IDF version-header include.

Project adaptation lives outside the vendor source in `include/PwmAudioOutput.h` and `src/PwmAudioOutput.cpp`. It uses one LEDC output, 8-bit PWM resolution, an 8 KB output ring buffer, and Timer Group 0 / Timer 0 on the pinned Arduino-ESP32 2.0.17 / ESP-IDF 4.4 framework. Do not reuse those timer/channel resources elsewhere in this POC.
