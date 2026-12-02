# Development HTTPS uplink

**English** · [Bahasa Indonesia](id/IOT_HTTPS.md)

For the complete order of work, naming rules and status codes, follow [Connect a station to the website](WEBSITE_CONNECTION.md).

## Provision a device

1. In the website's admin IoT Devices page, register the installed meter and select the profile used in the local dashboard. Gas also needs the site's gas feature and migration. [Gas provisioning](FLOW_METER.md#provision-a-website-node)
2. Download the device's `iot_credentials.local.h` and place it unchanged in `firmware/include/`. Build `heltec_v3` for that device. Keep the header and resulting image private. The public package ships without the header and logs locally.
3. Connect the station to Wi-Fi. Confirm the website receives an authenticated heartbeat and accepts readings for the selected profile.

## Diagnose delivery

TLS validates the server certificate, hostname and time. Check the transport code and the verified heartbeat response before accepting delivery. Measure free internal heap and its largest contiguous block with Wi-Fi, LoRa and the browser active. The PSRAM fields report zero on Heltec. [Field checks](VALIDATION.md)

At boot and after a station clock change, live and archived uploads wait for an accepted heartbeat with usable website time. Before the first accepted heartbeat, the uplink keeps the heartbeat status visible. After that, `clock_reference_unknown` means the reply provided no usable time or the station clock has changed since that reply. The uplink reports `clock_ahead_of_website` when the station clock is more than 240 seconds ahead. Heartbeats continue during either clock hold and after a confirmed reading payload rejection. A confirmed authorization or binding rejection on a reading, or a confirmed rejection of the heartbeat itself, stops both paths until reboot.
