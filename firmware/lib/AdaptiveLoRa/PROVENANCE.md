# Adaptive-LoRa source provenance

Upstream repository

https://github.com/gedxxe/Adaptive-LoRa.git

This copy contains unmodified files from commit `e6181be081638f9ebb29b0a94bff488161cdcfbf` (version 0.2.0-alpha.4, wire v7, schedule version 2). The [upstream license](LICENSE) applies. The [machine-readable manifest](provenance.json) records the same SHA-256 values.

The Heltec build uses these preprocessor definitions.

```text
-D ADAPTIVE_LORA_MULTICLIENT=1
-D ADAPTIVE_LORA_LINK_ADAPTATION=1
-D ADAPTIVE_LORA_ROTATING=1
-D ADAPTIVE_LORA_REGISTERED_CLIENTS=128
-D ADAPTIVE_LORA_SECURE=1
```

| Upstream path | SHA-256 |
| --- | --- |
| `include/board_pins.h` | `26327e86fa823eb679f530346a3e86318389d0a3293cbf7b3c8f39f55c2163bd` |
| `include/project_config.h` | `4f92d9c649c3c70e1329511a045d935401590996af2a4f637db3148fccb62715` |
| `include/radio_config.h` | `fa309cc02740ceda33597d5b73421d9ec349fda23a61bda26795e5f1f6d75946` |
| `include/research_roster.h` | `5b4d52d3664e84fe4c588f58467992e80ec719596ca5b2a4a8cdf6e33acc6503` |
| `LICENSE` | `3972dc9744f6499f0f9b2dbf76696f2ae7ad8af9b23dde66d6af86c9dfb36986` |
| `src/app/adr_policy.cpp` | `9fef49bbafb7563ac880410df60cb3aaa5c9bd89b6aed3804bab14b0b0185a39` |
| `src/app/adr_policy.h` | `0ccc0f8d718cb6c7e32bdf05f8b9dc569817dc7376b88ace176034cf1abcd650` |
| `src/app/config_storage.h` | `dd05399f01abb0dab159dc26a9d7800d30b3f21963d76fe4e893755e4ec942d1` |
| `src/app/multiclient_link.cpp` | `d872efa63f615371a4a555f856ce6bf6c2649ed065b12d53386a8fa08bc29406` |
| `src/app/multiclient_link.h` | `11952361922c7ab6aade21b1addf7cebfb7610bba23b0b33938a729c46f1330a` |
| `src/app/nvs_config_store.cpp` | `3aeb4d9d9de1679b2ca572c4a63a76020df2c1e719708f74f829aa5302eeaf20` |
| `src/app/nvs_config_store.h` | `eeddb7ab926d18e41f23fab3c60fddb000211f0a4523d504c26ee34ef28d8eab` |
| `src/app/payload_port.h` | `9964c3d5a0657782663ef458f66b3bb3f726cf91db6bf2cbfad50a98ddd23947` |
| `src/app/secure_link.cpp` | `2d84d60a51d49e63a89b9a4170b6e3c55980b842e48516f5e15f1bd22a16d0f0` |
| `src/app/secure_link.h` | `d23f7c1b3e488172582dcae857da0a50c7fa98d1f906f0de267cd9e101afc3c8` |
| `src/common/config/device_config.cpp` | `d1206949caf46bebbb7f0a29246c93187b47e647c7410c6b9efcfe9e6a72c534` |
| `src/common/config/device_config.h` | `3be8c150c77513db66548bc06a444bd93f7c6fe8ac5098cbdd05ff7319ca0b28` |
| `src/common/diagnostics/display_snapshot.h` | `760373ac7715c94416a26c7dce118dd1b9a496fe0707a69a3d7006268662f39e` |
| `src/common/diagnostics/serial_logger.cpp` | `ef68ff9928f9484bd7541eb63ccfe5576b57c66d2465e82273a8fab67e71a52d` |
| `src/common/diagnostics/serial_logger.h` | `43c7456228ab7e29fc4237584c798102dc6e6d15e3d2274d476fb051e6a54446` |
| `src/common/protocol/frame_codec.cpp` | `0d3e7ebee8a1ceb5de86775c7b08aae720f3155f2abd9caeb65498034dc1bfd1` |
| `src/common/protocol/frame_codec.h` | `619a7d2984c16955f71b18cc90ffa2aec8913aa6ab8525c79dfaeb729ee5618e` |
| `src/common/protocol/message_types.h` | `f01f4acbd9c02a526b46e09d9162d2b2f1abc4ce2511e2d83449488ae16eb7ca` |
| `src/common/protocol/multiclient_protocol.cpp` | `bbd5bf989a79e8787218783ae079a4c9fec63bb3a907a2d40108f3c133ede2ba` |
| `src/common/protocol/multiclient_protocol.h` | `0e3d19ad099816596bae194b5902e6dd25a03c5407663d51db980913059a8990` |
| `src/common/protocol/scheduled_protocol.cpp` | `2216dab909e31e8d8b897ec83d9bf3fab1e6d79cb3f5ea2ef889d531aa8a1ead` |
| `src/common/protocol/scheduled_protocol.h` | `55fa29cb4c7fe8266a238bf4cccdafe734e6de6811cfb1e742aa32d72571a604` |
| `src/common/protocol/secure_crypto.cpp` | `18e1da5db117eef3b690d07a5005930dced7455b1fb504fb95e014a55e1ea921` |
| `src/common/protocol/secure_crypto.h` | `0545437160d763f68f7c5ea676398da5db32000f5ebb2f3cca537847dfee9d35` |
| `src/common/protocol/secure_wire.h` | `122983bc7f299507194020acee7cfdbf3341fe1cda0936c9543a2bc45d3a9028` |
| `src/common/radio/radio_driver.cpp` | `c92e3afda8bd394a44ea2b410fe6013ce1a832580e0d5baebfb34d692983e92d` |
| `src/common/radio/radio_driver.h` | `c40345b39abb205fc369ae5dc781cd7c9548a3eb05f16f23df719950cc32dd5d` |
| `src/common/radio/radio_hardware.h` | `5f7d98aa057cbbf55bf7a4f50f2aa31917f8f9771ce9d6ccec73e065eaee0475` |
| `src/common/radio/radio_transport.h` | `f6e4f635e7c71ae35043daebd945937c970ca9c31d54ed397ce794d4e1fb0545` |
| `src/common/radio/sx1262_hardware.cpp` | `9642a3821c4e8a5da339cd6fcf47c3bb46c6b608a23be2a24053bc2d367d4dbd` |
| `src/common/radio/sx1262_hardware.h` | `116ff1ca59814f30e1516d2b18dfaa9c2be65f9e69c7473763f0251f8a62407e` |
