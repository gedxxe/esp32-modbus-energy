# Onboard LoRa uplink

**English** · [Bahasa Indonesia](id/LORA.md)

The 863–928 MHz Heltec hardware variant includes an SX1262. The software defaults to **915.000 MHz** and ships with LoRa disabled. The frequency control is limited to the board’s 863–928 MHz RF range. Fit a suitable antenna to the LoRa U.FL port before transmitting. The onboard routes are shown in the [radio diagram](assets/wiring-lora.svg). DIO2 controls the RF switch and DIO3 powers the 1.8 V TCXO.

## Configure through the ESP32 website

1. Open **Device & records → LoRa uplink** on the local dashboard. Set unique Node and Gateway IDs, the Network ID, shared key and radio parameters. Set matching values on the gateway. The Node ID is independent of the factory MAC and the Modbus slave ID.
2. Save the configuration and enable the radio. The active values shown in the panel come from firmware. Pair and Sample operate on the saved configuration. A listening SX1262 indicates successful driver initialization. Pairing requires an authenticated acknowledgement for the active session.
3. Observe the matching telemetry at the receiver. LoRa uses the existing [Energy Station v1 framing and authentication](LORA_PROTOCOL.md). A generic LoRaWAN gateway or receiver running another point-to-point protocol requires firmware compatible with that contract.

## Half-duplex operation and offline records

Wi-Fi carries the local dashboard. LoRa carries telemetry and requested checkpoints while using its own radio task on core 0. Core 1 handles meter and archive access. CAD contention, a shared airtime budget, ACK timeouts and retries can delay delivery. Checkpoint capture continues offline. The gateway can request an available saved day. Review the [shared-receiver topology](LORA_PTMP.md) before installing multiple nodes.

## Check the installed link

Match the channel and modulation on both ends. Check a valid HELLO acknowledgement, then correlate a sample at the gateway with its node, meter profile and capture timestamp. Inspect ACKs, RSSI/SNR, retries, CRC and authentication counters independently. Run this alongside Wi-Fi AP and station tests to establish coexistence on the target board.
