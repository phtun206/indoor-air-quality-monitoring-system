#pragma once

// Copy this file to "secrets.h" in the same folder and fill in your local credentials.
// "secrets.h" is listed in .gitignore so your real credentials are never pushed to GitHub.

#define WIFI_SSID        "YOUR_WIFI_SSID"       // 2.4 GHz WiFi network name
#define WIFI_PASS        "YOUR_WIFI_PASSWORD"   // WiFi password

#define MQTT_BROKER      "broker.emqx.io"       // EMQX Public MQTT broker (or your private broker)
#define MQTT_PORT        1883
#define MQTT_USER        ""                     // Leave empty for public broker
#define MQTT_PASS        ""

#define DEVICE_ID        "stm32-esp32-01"       // Must match Device ID in the Web / Desktop dashboard

// Optional 24/7 direct hardware alerts from ESP32 (leave empty "" to send alerts from Web Dashboard instead)
#define CALLMEBOT_APIKEY ""                     // Facebook Messenger CallMeBot API key (m.me/api.callmebot -> "create apikey")
#define ZALO_BOT_TOKEN   ""                     // Zalo Bot Platform token (bot.zaloplatforms.com)
#define ZALO_CHAT_ID     ""                     // Recipient Zalo chat_id from getUpdates
#define PUBLIC_WEB_URL   "https://phtun206.github.io/indoor-air-quality-monitoring-system/"
