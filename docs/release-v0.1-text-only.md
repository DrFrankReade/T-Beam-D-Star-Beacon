# V0.1 Text Only Release Notes

Status: stable bench release candidate, July 1, 2026.

Target hardware:

- LilyGO T-Beam T-BEAM-AXP2101-V1.2
- 433 MHz SX1278 radio
- OLED attached
- AXP2101 power-management chip
- PlatformIO / Arduino ESP32 build

In scope:

- RS-MS1 text send and receive from the web Messages tab
- Direct Bluetooth SPP bridge compatibility with RS-MS1A / RS-MS1I
- Native 20-character DV text configuration and test transmit from Config
- DPRS/GPS beacon generation and non-chat classification on receive
- GPS status page and manual-coordinate override
- Repeater/simplex frequency settings
- AP-mode web UI with optional client-mode fallback settings
- 256-message RAM chat history using PSRAM when present
- AXP2101 charger control with conservative LiPo/Li-ion safety gates
- 512 KB LittleFS partition, leaving flash headroom for future picture work

Out of scope:

- RS-MS1 picture send/receive UI
- Host-side picture tile/JPEG tooling
- D-Star voice/AMBE documentation or changes
- WiFi scan UI
- BLE replacement for Classic Bluetooth SPP

Known safety behavior:

- Charging is disabled unless `BatteryProfile=lipo`, `BatteryChargingEnabled=true`, a battery is detected, charge voltage/current are valid, and the measured cell voltage is within the firmware's safe window.
- LiFePO4 remains monitor-only because exposed AXP2101 charge targets start at 4.0 V.
- A deeply discharged LiPo below 3000 mV is treated as a lockout condition and should be inspected or recovered externally before using the board as a maintainer.

Stability notes:

- The working build moved large web/chat/debug buffers into PSRAM and stopped reserving large no-PSRAM fallback buffers in internal heap.
- After the heap refactor, live status improved from roughly 20 KB free internal heap / 12 KB largest block to roughly 38 KB free internal heap / 29 KB largest block.
- Continuous ping testing and repeated RS-MS1 text send/receive were stable after the heap change.

Recommended branch/tag:

```text
branch: codex/v0.1-text-only
tag:    v0.1-text-only
```
