# Betta splendens Virtual Aquarium

A relaxing, interactive virtual aquarium available in two versions:

1. **Web App (`index.html`)** — An HTML5 Canvas animation featuring a real-time day/night cycle, gradual plant growth, interactive glass cleaning.
2. **M5Stack Basic Firmware (`BettaAquarium/BettaAquarium.ino`)** — A portable ESP32 version for the 320x240 display with persistent storage (`Preferences`), button audio feedback, and flicker-free dirty-rectangle rendering.

## Repository Structure

```text
├── index.html                        # Web version (HTML5 Canvas + Tailwind)
├── BettaAquarium/
│   └── BettaAquarium.ino             # Hardware version for M5Stack Basic (ESP32)
└── README.md                         # Project documentation
```

## Features

### Web Version (`index.html`)

* **Day, Sunset, and Night Cycle**: Synced with your local clock, with a manual toggle to preview each lighting mode.
* **28-Day Plant Growth**: Vallisneria, Anubias, and Marimo moss balls grow over time. On day 28, glowing golden spores appear along with a baby Betta.
* **Interactive Care**:
  * Feed the fish up to twice a day and watch them swim toward the flakes.
  * Clean algae off the glass by dragging your mouse or finger across the screen.
  * Tap or click directly on a fish to make it say hello.
* **Auto-Save**: Progress is saved automatically in `localStorage`.

### M5Stack Basic Version (`BettaAquarium/BettaAquarium.ino`)

* **Landscape 320x240 Display**: Configured with `setRotation(0)`.
* **Optimized Rendering**: Uses a small local sprite for the fish and dirty-rectangle updates to avoid screen flicker on the SPI display.
* **Physical Button Controls**:
  * **`[A]` Feed**: Drops food up to twice a day.
  * **`[B]` Clean & Greet**: Restores glass cleanliness to 100% and makes the fish greet you.
  * **`[C]` Light**: Cycles through Day, Sunset, and Night modes.
* **Persistent Storage**: Saves aquarium state to flash memory using the `Preferences` library.

## Getting Started

### Web Version

Open `index.html` directly in your browser, or host it via **GitHub Pages** (`Settings -> Pages -> Branch: main`).

### M5Stack Basic Version

**Requirements**

* Arduino CLI or Arduino IDE
* ESP32 board core (`esp32:esp32`)
* Libraries: `M5Unified` and `M5GFX`

**Compile and Upload with `arduino-cli`** Replace the serial port with the one assigned to your device (for example, `/dev/cu.usbserial-0xxxxxxx` on macOS or `COM3` on Windows):

```bash
arduino-cli compile --fqbn esp32:esp32:m5stack_core ./BettaAquarium && \
arduino-cli upload -p /dev/cu.usbserial-xxxxxxx --fqbn esp32:esp32:m5stack_core ./BettaAquarium
```
