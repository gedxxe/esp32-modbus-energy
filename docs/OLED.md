# OLED and USER button

**English** · [Bahasa Indonesia](id/OLED.md)

Tap **USER** to cycle pages. In power mode, the pages show energy, morning captures, evening captures, Wi-Fi/LoRa and diagnostics. In gas mode, the first two pages show standard flow and 24 hourly consumption bars.

![Representative OLED pages](assets/oled-pages.svg)

Hold USER for about one second on a power capture page to browse its slots. On other pages this toggles alarm mute. If the screen is idle, the first press only wakes it and returns to the first page. Set the idle timeout in **Device & records**.

Open the **WI-FI / LORA** page to read AP and station IPs and see whether LoRa is off, initializing, waiting for an authenticated ACK, or paired. Use the browser dashboard to change connection settings. The GPIO35 LED lights while an AP or station connection is available.

At startup the OLED holds the splash for three seconds before showing progress. Wi-Fi and acquisition start even if the OLED is absent. The 128 × 64 display and the DS3231 use separate I²C controllers. Use `OLED_ROTATE_180` to rotate the display. [Board configuration](../firmware/include/board.h)
