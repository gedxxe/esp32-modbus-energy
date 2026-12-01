# OLED and USER button

**English** · [Bahasa Indonesia](id/OLED.md)

The onboard 128 × 64 display and external DS3231 use separate hardware I²C controllers. The display shows a three-second splash before the progress animation. If OLED detection fails, Wi-Fi and acquisition still start. The display begins in its native orientation, with rotation controlled by `OLED_ROTATE_180` in [board.h](../firmware/include/board.h).

![Representative OLED pages](assets/oled-pages.svg)

Tap **USER** to cycle the energy, morning captures, evening captures, Wi-Fi/LoRa and diagnostics pages. Hold USER for about one second to browse the saved slots on a capture page or toggle alarm mute elsewhere. A press that wakes the idle animation returns to the energy page and is consumed. Set the idle timeout under **Device & records**.

Open the **WI-FI / LORA** page to read AP and station IPs and see whether LoRa is off, initializing, waiting for an authenticated ACK, or paired. Use the browser dashboard to change connection settings. The GPIO35 LED lights while an AP or station connection is available.
