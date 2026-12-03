"""Select the RS485 pin map at build time without touching the shared SDK cache.

The Rev.3 perfboard map in HeltecBoardPins.h is the default. Set
`custom_rs485_pins = bench` in platformio.ini, or the environment variable
MIDEA_RS485_PINS=bench, to build for the bench wiring of the standalone gas flow
monitor (DI=GPIO4, RO=GPIO5, DE+/RE=GPIO6). The choice is a compiler define, so it
does not change the SDK bootstrap key and never triggers an SDK rebuild.
"""
Import("env")
import os

choice = (env.GetProjectOption("custom_rs485_pins", "") or os.environ.get("MIDEA_RS485_PINS", "")).strip().lower()
if choice == "bench":
    env.Append(CPPDEFINES=["MIDEA_BENCH_RS485_PINS"])
    print("RS485 pin map: BENCH (DI=GPIO4, RO=GPIO5, DE+/RE=GPIO6; DS3231 on GPIO47/48, buzzer GPIO7)")
elif choice not in ("", "rev3"):
    print("Unknown RS485 pin map '%s'. Use rev3 or bench." % choice)
    env.Exit(1)
