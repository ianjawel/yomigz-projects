# JAWEL FAMILY WIFI MANAGER

ESP32 family Wi-Fi hotspot and management dashboard. This repository is a **backup/reference copy** of the firmware and setup notes. The live dashboard runs on the ESP32, not on GitHub Pages.

## Hardware and software
- Target: classic ESP32 / ESP32 Dev Module (not ESP32-C3)
- Arduino IDE with Arduino-ESP32 **3.x** core (the sketch uses `WiFi.AP.enableNAPT(true)`)
- Connects to an existing 2.4 GHz Wi-Fi network
- Dashboard hotspot SSID: `JAWEL FAMILY WIFI`
- Dashboard address: http://192.168.4.1/

## Before flashing — change the hotspot password
Open `JAWEL_FAMILY_WIFI_MANAGER.ino` and change:
```cpp
const char* AP_PASS = "CHANGE_ME_1234";
```
Use a unique password of at least 8 characters. Never commit your real Wi-Fi passwords or private credentials to this public repository.

## Features in this firmware
- ESP32 access point plus upstream Wi-Fi station mode
- NAPT internet sharing attempt
- Wi-Fi scan and upstream Wi-Fi setup through the dashboard
- Connected-device listing and manual naming
- Device block/allow list stored in ESP32 Preferences
- Custom DNS domain block list (for example, `roblox.com`)
- DNS forwarding to Cloudflare DNS (1.1.1.1)

## Setup
1. Install Arduino IDE and the ESP32 board package.
2. Select **ESP32 Dev Module** (confirm your exact board first).
3. Open `JAWEL_FAMILY_WIFI_MANAGER.ino`.
4. Change `AP_PASS` as described above.
5. Compile and upload to the ESP32.
6. Connect a phone/computer to `JAWEL FAMILY WIFI`.
7. Open http://192.168.4.1/ in a browser.
8. Scan for your 2.4 GHz home Wi-Fi, select it, and enter its password in the dashboard.

## Important limitations
- This source has **not been compiled or tested as part of this GitHub upload**. Verify it on the exact ESP32 board and Arduino-ESP32 core version before relying on it.
- DNS domain blocking is not foolproof. Private DNS, encrypted DNS, VPNs, apps using hard-coded IP addresses, or other network paths can bypass it.
- The device block function uses Wi-Fi deauthentication and should not be treated as a strong security boundary.
- GitHub Pages hosts only this documentation. It does not run the ESP32 dashboard.
- Do not rely on this prototype as the sole parental-control or network-security measure.

## Files
- `JAWEL_FAMILY_WIFI_MANAGER.ino` — firmware source
- `index.html` — project information page
