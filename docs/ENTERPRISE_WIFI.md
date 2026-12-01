# Enterprise Wi-Fi

**English** · [Bahasa Indonesia](id/ENTERPRISE_WIFI.md)

## Wi-Fi Enterprise

1. Join the Energy Station's local AP, open **Device & records → Wi-Fi**, and select **Client + AP recovery** or **AP + client**.
2. Scan or enter the SSID, select **Enterprise**, and enter the account and exact RADIUS DNS name confirmed by IT. Keep automatic outer identity unless IT gives a separate value. For a private PKI, upload its CA in the advanced settings.
3. Set the DS3231 clock explicitly before connecting. Save and allow eight seconds for the interface to switch. The panel shows authentication and DHCP separately. Use the OLED's **WI-FI / LORA** page to recover the current AP or station IP.
4. A station is online after a fresh matching GOT_IP event. Check the lease and reach the dashboard at the new IP, then repeat after router loss. Use [validation](VALIDATION.md) for the hardware acceptance gates.

## Connection and storage

The Heltec uses PEAP with EAP-MSCHAPv2 and checks the RADIUS certificate chain, validity, key usage and configured server DNS name. The pinned SDK uses the public CA bundle by default. For private PKI, provide its CA in PEM. Measure internal RAM headroom on Heltec during the handshake.

Send new credentials through the WPA2-protected local AP. An unchanged login can be retried through either local interface. HTTP status omits the credentials and stock NVS stores them without encryption.
