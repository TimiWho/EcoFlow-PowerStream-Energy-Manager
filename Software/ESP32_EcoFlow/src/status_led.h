#pragma once

#include <Arduino.h>
#include <atomic>
#include <esp32-hal-rgb-led.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

//=================================================
// WS2812-Statusanzeige fuer DELTA 2 Max und PowerStream.
// Der eigene Task schreibt die LED auch waehrend eines blockierenden OTA-Aufrufs.
// Die Netzwerk-Task meldet nur den Zustand. BLE und MQTT bedienen die LED nicht.
class StatusLed {
public:
  StatusLed(int pin, bool rgbOrder) : pin_(pin), rgbOrder_(rgbOrder) {}

  bool begin() {
    if (pin_ < 0) return true;
    return xTaskCreate(run, "EcoFlowLED", 3072, this, 1, nullptr) == pdPASS;
  }

  void startUpdate() { state_.store(State::Update); }

  void update(bool updating, bool wifi, bool mqtt, bool ble, bool fresh) {
    if (updating) startUpdate();
    else if (!wifi) state_.store(State::NoWifi);
    else if (!mqtt) state_.store(State::NoMqtt);
    else if (!ble) state_.store(State::NoBle);
    else if (!fresh) state_.store(State::Stale);
    else state_.store(State::Ok);
  }

private:
  enum class State : uint8_t { Ok, Stale, NoBle, NoMqtt, NoWifi, Update };
  struct Pattern {
    uint32_t rgb;
    uint8_t pulses;
  };

  // RGB-Helligkeit (0..255 je Kanal) fuer eine dezente Anzeige begrenzen.
  static Pattern pattern(State state) {
    switch (state) {
      case State::Ok:     return {0x001800, 2};
      case State::Stale:  return {0x181000, 1};
      case State::NoBle:  return {0x101010, 1};
      case State::NoMqtt: return {0x180000, 2};
      case State::NoWifi: return {0x180000, 1};
      case State::Update: return {0x000018, 1};
    }
    return {0, 0};
  }

  static void run(void* argument) {
    StatusLed& led = *static_cast<StatusLed*>(argument);
    State previous = led.state_.load();
    uint32_t cycleStart = millis();
    uint32_t lastColor = UINT32_MAX;
    for (;;) {
      const uint32_t now = millis();
      const State state = led.state_.load();
      if (state != previous) {
        previous = state;
        cycleStart = now;
      }
      const Pattern signal = pattern(state);
      const bool updating = state == State::Update;
      const uint32_t period = updating ? 1000 : 5000;
      const uint32_t phase = (now - cycleStart) % period;
      cycleStart = now - phase;
      // Kurzsignale mit 150 ms an / 150 ms aus. Beim Update 500 ms an / aus.
      const bool lit = updating ? phase < 500 : phase / 300 < signal.pulses && phase % 300 < 150;
      const uint32_t color = lit ? signal.rgb : 0;
      if (color != lastColor) {
        led.writeColor(color);
        lastColor = color;
      }
      vTaskDelay(pdMS_TO_TICKS(25));
    }
  }

  void writeColor(uint32_t color) const {
    const auto red = static_cast<uint8_t>(color >> 16);
    const auto green = static_cast<uint8_t>(color >> 8);
    const auto blue = static_cast<uint8_t>(color);
    // neopixelWrite sendet immer Gruen, Rot, Blau. Bei RGB-LEDs tauschen
    // wir die ersten beiden Argumente, bevor der Core die Daten ausgibt.
    neopixelWrite(static_cast<uint8_t>(pin_), rgbOrder_ ? green : red,
                  rgbOrder_ ? red : green, blue);
  }

  const int pin_;
  const bool rgbOrder_;
  std::atomic<State> state_{State::NoWifi};
};
