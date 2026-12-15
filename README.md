[English](README.md) | [简体中文](README.zh-CN.md)

# Sleep Environment Detector

An Arduino-based sleep environment monitor that detects nighttime automatically via ambient light, collects and averages CO₂, temperature, humidity, and noise data during sleep, and displays a summary of averages when the session ends.

**This project is for academic research purposes only. It does not constitute any medical advice and is not a medical device. Users are advised to strictly follow medical advice.**

## Features

- **Automatic start/stop**: After light stays below the threshold for 10 seconds, hold the button for 5 seconds to confirm starting monitoring; after light stays above the threshold for 10 seconds, hold the button for 5 seconds to confirm ending it.
- **Data collection**: During monitoring, SCD-30 CO₂/temperature/humidity readings are accumulated, along with relative noise level from the microphone.
- **Summary display**: After the session ends, the LCD shows the average of each metric; press the button to page through them.

## Hardware

| Component | Interface | Notes |
|-----------|-----------|-------|
| BH1750 | I²C | Ambient light sensor |
| SCD-30 | I²C (0x61) | CO₂ / temperature / humidity |
| Waveshare LCD1602 RGB | I²C | 16×2 RGB display |
| Microphone module | A0 | Analog input, reads relative noise (not dB) |
| Button | A3 | HIGH when pressed, LOW when released |

## Operating Logic

1. **Power-on**: Initialize sensors and LCD, enter `WAITING_FOR_DARK` state.
2. **Waiting for darkness**: Once light ≤ `DARK_THRESHOLD_LUX` for `DARK_CONFIRM_MS`, hold the button for 5 seconds to start monitoring.
3. **Monitoring**: Poll SCD-30 every 500 ms; the microphone computes relative noise over 1-second windows; data is accumulated into per-metric averages.
4. **Bright light detected**: Once light ≥ `BRIGHT_THRESHOLD_LUX` for `BRIGHT_CONFIRM_MS`, hold the button for 5 seconds to end monitoring and enter `SHOWING_SUMMARY`.
5. **Summary**: Displays 4 pages of averages (CO₂ → temperature → humidity → noise); short-press the button to page through.

## Display and Interaction

- **Short press**: Wake the screen; when already awake, advance to the next page.
- **Long press (5 s)**: Only effective when the threshold condition is met; confirms start/end of monitoring.
- **Auto sleep**: Screen turns off after 30 seconds of inactivity.
- **Status colors**: Blue = waiting/monitoring, green = summary, orange = threshold met and awaiting long-press confirmation.

## Tunable Parameters

Edit at the top of the sketch:

```cpp
DARK_THRESHOLD_LUX    // Light threshold for darkness detection
BRIGHT_THRESHOLD_LUX  // Light threshold for brightness detection
DARK_CONFIRM_MS       // How long darkness must persist
BRIGHT_CONFIRM_MS     // How long brightness must persist
SOUND_WINDOW_MS       // Noise statistics window
SENSOR_POLL_MS        // SCD-30 polling interval
DISPLAY_TIMEOUT_MS    // Screen sleep timeout
BUTTON_HOLD_MS        // Long-press confirmation duration