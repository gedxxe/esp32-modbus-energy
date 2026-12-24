"""Link ESP-IDF's dynamic TLS record buffers into the Arduino application.

ESP-IDF enables CONFIG_MBEDTLS_DYNAMIC_BUFFER through linker --wrap options that its
CMake build adds (components/mbedtls/CMakeLists.txt). The Arduino link used here does
not inherit them, so without this script the SDK option compiles but the application
still calls the ordinary fixed-buffer mbedTLS functions. Keep this list identical to the
pinned ESP-IDF CMakeLists.

SOCKET holds the two functions through which every TLS session reads and writes its
socket. firmware/src/iot_uplink.cpp wraps them to limit the time of a whole request.
"""
Import("env")
from pathlib import Path

WRAPPED = (
    "mbedtls_ssl_write_client_hello",
    "mbedtls_ssl_handshake_client_step",
    "mbedtls_ssl_tls13_handshake_client_step",
    "mbedtls_ssl_handshake_server_step",
    "mbedtls_ssl_tls13_handshake_server_step",
    "mbedtls_ssl_read",
    "mbedtls_ssl_write",
    "mbedtls_ssl_session_reset",
    "mbedtls_ssl_free",
    "mbedtls_ssl_setup",
    "mbedtls_ssl_send_alert_message",
    "mbedtls_ssl_close_notify",
)
SOCKET = ("mbedtls_net_recv", "mbedtls_net_send")
env.Append(LINKFLAGS=["-Wl,--wrap=" + name for name in SOCKET])

sdk = Path(env.PioPlatform().get_package_dir("framework-arduinoespressif32-libs"))
variant = env.GetProjectOption("board_build.arduino.memory_type", "qio_qspi")
header = sdk / "esp32s3" / variant / "include" / "sdkconfig.h"
if header.is_file() and "#define CONFIG_MBEDTLS_DYNAMIC_BUFFER 1\n" in header.read_text(encoding="utf-8"):
    env.Append(LINKFLAGS=["-Wl,--wrap=" + name for name in WRAPPED])
    print("Linking mbedTLS dynamic TLS record buffers")
