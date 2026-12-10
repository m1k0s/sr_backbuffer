#!/bin/bash
# Fails if code under platforms/, lib/ or apps/ uses an Arduino API, so that the ESP32 platform
# builds on plain ESP-IDF (platforms/esp32/AGENTS.md):
#
#   tools/check/arduino.sh
#
# It looks for the Arduino core's and its libraries' headers, calls to its functions (millis,
# delay, pinMode, digitalRead, analogReadMilliVolts, setCpuFrequencyMhz and the rest) and its
# objects (Serial, Wire, LittleFS), and prints each line it finds, comments too. Arduino's entry
# points (setup and loop) are allowed: main_esp32.cpp defines them for PlatformIO's Arduino
# framework. PROGMEM is not Arduino's alone (sr_backbuffer.h defines it).
set -e
cd "$(dirname "$0")/../.."
[ $# = 0 ] || { sed -n '2,/^set -e/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//' >&2; exit 2; }

headers='Arduino|Wire|LittleFS|SPIFFS|FS|SD|SD_MMC|SPI|HardwareSerial|HWCDC|USBCDC|USB'
headers="$headers|Preferences|WiFi|Esp|pgmspace|esp32-hal[A-Za-z0-9_-]*"
functions='millis|micros|delay|delayMicroseconds|yield|pinMode|digitalRead|digitalWrite'
functions="$functions|digitalPinToInterrupt|analogRead|analogReadMilliVolts|analogReadResolution"
functions="$functions|analogSetAttenuation|analogWrite|attachInterrupt|attachInterruptArg"
functions="$functions|detachInterrupt|ledcAttach|ledcWrite|tone|noTone|shiftIn|shiftOut|pulseIn"
functions="$functions|setCpuFrequencyMhz|getCpuFrequencyMhz|getApbFrequency"
functions="$functions|getArduinoLoopTaskStackSize|xTaskCreateUniversal|psramFound|ps_malloc"
functions="$functions|temperatureRead"
objects='Serial[0-9]?|Wire[0-9]?|LittleFS|SPIFFS|SD|SPI|ESP|Preferences'
# A name not part of a longer one (platform_millis, vTaskDelay).
before='(^|[^A-Za-z0-9_])'
pattern="#[[:space:]]*include[[:space:]]*[<\"]($headers)\.h[>\"]"
pattern="$pattern|$before($functions)[[:space:]]*\(|$before($objects)\.[A-Za-z_]"

# Sources git has or would add, not build output.
paths=
for folder in platforms lib apps; do
    for extension in c cpp h hpp m ino; do
        paths="$paths $folder/*.$extension"
    done
done
found=$(git grep -nE --untracked "$pattern" -- $paths || true)
if [ -n "$found" ]; then
    echo "$found"
    echo "arduino.sh: Arduino APIs above: use ESP-IDF's (platforms/esp32/AGENTS.md)" >&2
    exit 1
fi
echo "arduino.sh: no Arduino APIs in platforms/, lib/ or apps/"
