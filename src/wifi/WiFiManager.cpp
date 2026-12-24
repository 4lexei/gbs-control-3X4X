#include "WiFiManager.h"
#include "../core/Globals.h"
#include "../web/WebSocketHandler.h"
#include "../web/WebServer.h"
#include <ArduinoOTA.h>
#include <DNSServer.h>
#ifdef ESP8266
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#else
#include <WiFi.h>
#include <ESPmDNS.h>
#endif

void handleWiFi(boolean instant)
{
    static unsigned long lastTimePing = millis();
    if (rto->webServerEnabled && rto->webServerStarted) {
#ifdef ESP8266
        MDNS.update();
#endif

#ifdef ESP32
        webSocket.loop();
#endif
        persWM.handleWiFi(); // if connected, returns instantly. otherwise it reconnects or opens AP

        // (after v148zb) Wi-Fi supervisor: persWM only handles the first connection, and after that only the SDK's own
        // reconnection stands between a dropped link and a board nobody can reach. If the link was up and has been down for
        // more than 10 s (station mode only, not during a firmware upload): ask the SDK to reconnect every 10 s and, after
        // 40 s, drop the link and begin again with the stored network
        {
            static unsigned long downSince = 0;
            static unsigned long lastKick = 0;
            static bool wasUp = false;
            const unsigned long now = millis();
            if (WiFi.getMode() == WIFI_STA && WiFi.status() == WL_CONNECTED) {
                wasUp = true;
                downSince = 0;
            } else if (wasUp && WiFi.getMode() == WIFI_STA && !webUpdateBusy()) {
                if (!downSince) {
                    downSince = now;
                    lastKick = now;
                } else if (now - downSince > 10000UL && now - lastKick > 10000UL) {
                    lastKick = now;
                    if (now - downSince < 40000UL) {
                        WiFi.reconnect();
                    } else {
                        WiFi.disconnect();
                        WiFi.begin();
                    }
                }
            }
        }

        // Only process DNS requests if we are in AP mode (Captive Portal)
        // Attempting to process requests in STA mode (where DNSServer is stopped) causes UDP errors on ESP32
        if (WiFi.getMode() == WIFI_AP || WiFi.getMode() == WIFI_AP_STA) {
            dnsServer.processNextRequest();
        }

        if ((millis() - lastTimePing) > 953) { // slightly odd value so not everything happens at once
            // Note: ping/pong now handled by webSocket.enableHeartbeat() in setup()
        }
        if (((millis() - lastTimePing) > 973) || instant) {
            if ((webSocket.connectedClients(false) > 0) || instant) { // true = with compliant ping
                updateWebSocketData();
            }
            lastTimePing = millis();
        }
    }

    if (rto->allowUpdatesOTA) {
        ArduinoOTA.handle();
    }
    yield();
}

