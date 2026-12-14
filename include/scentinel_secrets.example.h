#pragma once
// Copy to include/scentinel_secrets.h (gitignored) and fill in real values.
// Nothing here is committed. The firmware compiles without it: networking stays
// disabled and the device keeps sensing and printing to serial.
//
//   cp include/scentinel_secrets.example.h include/scentinel_secrets.h

// --- Wi-Fi -----------------------------------------------------------------
#define SCENTINEL_WIFI_SSID "your-ssid"
#define SCENTINEL_WIFI_PASSWORD "your-password"

// Optional ESP32-C3 SuperMini radio overrides (defaults: WIFI_POWER_8_5dBm, "ID")
// #define SCENTINEL_WIFI_TX_POWER WIFI_POWER_8_5dBm
// #define SCENTINEL_WIFI_COUNTRY_CODE "ID"

// --- backend ---------------------------------------------------------------
// Local:  http://192.168.1.23:8010
// Hybrid: https://<machine>.<tailnet>.ts.net
#define SCENTINEL_BACKEND_URL "http://192.168.1.23:8010"

// --- device identity -------------------------------------------------------
#define SCENTINEL_DEVICE_ID "scentinel-01"
#define SCENTINEL_DEVICE_KEY "change-me-shared-with-backend"

// --- TLS -------------------------------------------------------------------
// Required when the URL is https://. Paste the PEM of the CA that signed the
// tunnel certificate (Tailscale Funnel uses a public CA: ISRG Root X1 for
// Let's Encrypt). Certificate verification is never disabled.
#define SCENTINEL_TLS_CA_PEM \
  "-----BEGIN CERTIFICATE-----\n" \
  "REPLACE_WITH_CA_PEM\n" \
  "-----END CERTIFICATE-----\n"
