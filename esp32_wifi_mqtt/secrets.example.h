#pragma once

// Copy this file to "secrets.h" in the same folder and fill in your local WiFi credentials.
// "secrets.h" is listed in .gitignore so your real credentials are never pushed to GitHub.

#define WIFI_SSID   "YOUR_WIFI_SSID"       // 2.4 GHz WiFi network name
#define WIFI_PASS   "YOUR_WIFI_PASSWORD"   // WiFi password

#define MQTT_BROKER "broker.emqx.io"       // EMQX Public MQTT broker (or your private broker)
#define MQTT_PORT   1883
#define MQTT_USER   ""                     // Leave empty for public broker
#define MQTT_PASS   ""

#define DEVICE_ID   "stm32-esp32-01"       // Must match Device ID in the Web / Desktop dashboard
