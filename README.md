# ESP Useless Box

> It knows you want to press the switch. It has other plans.

A Wi-Fi-controlled, mood-driven useless box built around a NodeMCU ESP8266. Two MG995 servos perform a collection of increasingly dramatic switch-avoidance routines, while a 1.3-inch SH1106 OLED gives the box a changing face.

## What it does

- **Six switch-avoidance routines:** ninja peek, fake retreat, triple feint, panic dance, slow reveal, and boss countdown.
- **Mood-aware behavior:** the web control changes the mood; mood influences which routines are selected and how quickly the servos move.
- **Expressive OLED face:** original idle, curious, surprised, suspicious, happy, and sleepy expressions, with blinking and subtle eye movement.
- **Relax mode:** when the physical switch is off, the box cycles through relaxed expressions.
- **Browser controls:** choose a mood, adjust servo speed, or trigger a routine from a phone or computer on the same Wi-Fi network.
- **Boot status:** the OLED shows Wi-Fi connection information for five seconds, then switches to the animated face.

## Hardware

| Part | Notes |
| --- | --- |
| NodeMCU ESP8266 | The sketch uses ESP8266 libraries and NodeMCU pin labels. |
| 2 × MG995 servo | Head and hand mechanism |
| 1.3-inch I²C OLED | 128 × 64 SH1106 display |
| Momentary switch | Uses the internal pull-up |
| External servo power supply | Size for the servos' current demand; do not power MG995 servos from the board's 3.3 V pin. |

### Wiring

| Device | NodeMCU pin |
| --- | --- |
| Head servo signal | D5 |
| Hand servo signal | D6 |
| Switch | D7 to GND when pressed |
| OLED SDA | D2 |
| OLED SCL | D1 |

Power the servos from a suitable external supply and connect its ground to NodeMCU GND. Keep the OLED on the board's appropriate logic supply. Check your exact board and module pinout before wiring.

## Get started

1. Install the **ESP8266 Arduino core** and the **U8g2** library in Arduino IDE.
2. Open `esp32_plc.ino` and select **NodeMCU 1.0 (ESP-12E Module)** (or the matching ESP8266 board).
3. Set `WIFI_SSID` and `WIFI_PASSWORD` near the top of the sketch to your own network credentials. Keep your real credentials private; do not commit them to a public repository.
4. Check the servo endpoints for your mechanism. The sketch uses 500–2500 µs pulses and positions up to 180°. Servo revisions and linkages vary; reduce the range if a servo buzzes, stalls, or presses against a hard stop.
5. Upload the sketch. During boot, the OLED displays the Wi-Fi status for five seconds.
6. Find the ESP8266's IP address in the Arduino Serial Monitor at 115200 baud, then open `http://<device-ip>/` on a device connected to the same Wi-Fi network.
7. Use the web sliders to change mood and servo speed, or trigger a routine. Press the physical switch to start its random reaction.

## Servo speed and safety

The web speed control ranges from 70% to 300%. Mood and facial expression also influence movement speed: calm and sleepy behavior is slower, while more dramatic expressions move faster. This changes how quickly the sketch steps through servo positions; it cannot exceed the servo's physical speed or available power.

MG995 servos can draw substantial current, especially under load. Use a regulated supply rated for the servos, share ground with the NodeMCU, and test the mechanism with the switch disconnected before allowing it to press a real switch. Keep fingers clear of moving linkages.

## Network note

The web interface is served over plain HTTP and has no login. Use it only on a trusted local network; do not expose the device directly to the internet. Configure credentials locally and never publish your Wi-Fi password.

## Project files

- `esp32_plc.ino` — complete Arduino sketch, including the web interface, OLED expressions, switch logic, and servo routines.
- `README.md` — hardware, wiring, setup, and safety notes.

## License

No license is currently included. Please contact the project owner before reusing or redistributing this project.
