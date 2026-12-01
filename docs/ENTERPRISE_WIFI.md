# Enterprise Wi-Fi

**English** · [Bahasa Indonesia](id/ENTERPRISE_WIFI.md)

## Wi-Fi Enterprise

1. Join the Energy Station's local AP, open **Device & records → Wi-Fi**, and select **Client + AP recovery** or **AP + client**.
2. Scan or enter the SSID, select **Enterprise**, and enter the username and password. If IT gives you the RADIUS DNS name, enter it. Otherwise use [Trust the first server certificate](#trust-the-first-server-certificate), which needs no CA file. Keep automatic outer identity unless IT gives a separate value. A private CA upload stays available in the advanced settings.
3. Check the device clock before connecting. A valid DS3231 or a fresh NTP sync is needed for certificate dates. Save and allow eight seconds for the interface to switch. The panel shows authentication and DHCP separately. Use the OLED's **WI-FI / LORA** page to recover the current AP or station IP.
4. A station is online after a fresh matching GOT_IP event. Check the lease and reach the dashboard at the new IP, then repeat after router loss. Use [validation](VALIDATION.md) for the hardware acceptance gates.

## Connection and storage

The Heltec uses PEAP with EAP-MSCHAPv2 and checks the RADIUS certificate chain, validity, key usage and, when one is set, the server DNS name. The pinned SDK uses the public CA bundle by default. For private PKI, provide its CA in PEM. Measure internal RAM headroom on Heltec during the handshake.

New credentials are sent only through the protected local AP. An unchanged saved login can be retried over either local interface. New credentials never appear in HTTP status. The default AP uses WPA2, and stock NVS credentials are stored without encryption.

## Trust the first server certificate

The public CA bundle is the default. When the office CA or server name is unavailable, open the protected AP, select the Enterprise SSID, and check **Trust the first server certificate**. Enter the PEAP username and password, then save. You can leave the server name blank or enter a name confirmed by IT. Use a known network for enrollment because the first connection trusts the server it reaches without an independent CA. The login's outer identity remains configurable.

The firmware records the authenticated leaf certificate's SHA-256 fingerprint, subject common name and issuer for that SSID. Subsequent connections require that exact leaf, including after restarting the device. The pinned ESP-IDF 5.5.5 supplicant installs an EAP-only TLS verifier before inner authentication. Leaf validity dates, key usage and a configured server name remain enforced.

If the panel says **Server certificate changed**, reconnect the operator's browser through the recovery AP. Compare the displayed replacement fingerprint with the fingerprint supplied by IT. Confirm the check and select **Approve replacement certificate**. The device verifies the saved fingerprint in flash before retrying. A certificate rotation or a different RADIUS leaf in a server pool also triggers this step.

SNTP starts after the station obtains a lease. On a cold boot with a failed RTC and no prior sync, PEAP needs a working clock before it can associate. A Personal network or hotspot with internet access can supply the initial NTP sync before switching to Enterprise.
