// Copy to firmware/include/iot_credentials.local.h (ignored by Git).
// DEVELOPMENT DEVICES ONLY. Values must match an explicitly registered
// meter/source in the website's development database; production remains off.
#pragma once
#define IOT_DEV_ENABLED 1
// Any HTTPS origin that implements the ingest API works. A public deployment
// can use the public CA bundle. For a LAN server on IP:port, install the
// long-lived root of its internal CA over USB with website-endpoint
// (see docs/MANUAL.md#private-website-endpoint). The firmware accepts only
// CA certificates in this PEM and rejects a server leaf.
#define IOT_DEV_ENDPOINT "https://YOUR-SERVER.example/api/iot-ingest"
#define IOT_DEV_DEVICE_ID "dev_source"
#define IOT_DEV_METER_ID "meter_1"
#define IOT_DEV_METER_PROFILE "fort"
#define IOT_DEV_BEARER "PASTE_43_CHARACTER_BASE64URL_KEY_FROM_PRIVATE_DEVICE_REGISTRATION"
