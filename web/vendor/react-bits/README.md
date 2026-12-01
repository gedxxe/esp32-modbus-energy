# React Bits components

These files come from [DavidHDev/react-bits](https://github.com/DavidHDev/react-bits), commit `e12c22192ac7b4b452c5e2feb9b586d74765d696`.

- **WakeSlider** draws the observed UART replay. It is an inert visual hidden from assistive controls.
- **Counter** renders the local clock and the primary kWh value.
- **FadeContent**, **SpotlightCard**, and **StarBorder** remain as upstream references outside the runtime bundle. FadeContent depends on GSAP and ScrollTrigger.

Copyright 2026 David Haz. See [LICENSE.md](LICENSE.md) for MIT + Commons Clause terms. These files are excluded from the project's GPL-3.0-only grant. The browser can read the complete dependency notices at `/assets/third-party.txt` without an internet connection.

`upstream.json` records the Git blob SHA for each vendored file. The dashboard's adapters, playback policy and CSS are outside this directory.
