# Enterprise Wi-Fi

**English** · [Bahasa Indonesia](id/ENTERPRISE_WIFI.md)

The Heltec uses PEAP with EAP-MSCHAPv2. The firmware checks the RADIUS certificate chain, validity time, key usage and configured server DNS name. The pinned SDK uses the full public CA bundle by default. A deployment can supply its private CA in PEM form. Heltec allocates TLS from internal RAM, so measure handshake headroom on the real board.

1. Join the Energy Station's local AP, open **Device & records → Wi-Fi**, and select **Client + AP recovery** or **AP + client**.
2. Scan or enter the SSID, select **Enterprise**, and enter the account and exact RADIUS DNS name confirmed by IT. Keep automatic outer identity unless IT gives a separate value. For a private PKI, upload its CA in the advanced settings.
3. Set the DS3231 clock explicitly before connecting. Save and allow eight seconds for the interface to switch. The panel shows authentication and DHCP separately. Use the OLED's **WI-FI / LORA** page to recover the current AP or station IP.
4. A station is online after a fresh matching GOT_IP event. Check the lease and reach the dashboard at the new IP, then repeat after router loss. Use [validation](VALIDATION.md) for the hardware acceptance gates.

New credentials are sent only through the protected local AP. An unchanged saved login can be retried over either local interface. New credentials never appear in HTTP status. The default AP uses WPA2, and stock NVS credentials are stored without encryption.
