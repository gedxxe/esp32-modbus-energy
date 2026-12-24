"""Keep private data out of a public release package. `--self-test` checks the rules."""
from fnmatch import fnmatch
import re
import sys

PRIVATE_NAMES = ("*.local.h", "client-*.csv", "gateway_credentials*.json", "coredump*.bin")
# The shapes that tools/check_iot_provision.py accepts. A public image has only the prompt
# "https://host[:port]/api/iot-ingest", which is no complete address.
ENDPOINT = re.compile(rb"https://[A-Za-z0-9.-]+(?::[0-9]+)?/api/iot-ingest")
DEVICE_KEY = re.compile(rb"(?<![A-Za-z0-9_-])[A-Za-z0-9_-]{43}(?=\0)")


def private_name(name):
    return any(fnmatch(name.lower(), pattern) for pattern in PRIVATE_NAMES)


def private_content(image):
    """Name what an image holds, never the value."""
    found = []
    if ENDPOINT.search(image):
        found.append("website endpoint")
    # Random base64url of 32 bytes has all three classes. A long identifier in the SDK does not.
    if any(re.search(rb"[A-Z]", key) and re.search(rb"[a-z]", key) and re.search(rb"[0-9]", key)
           for key in DEVICE_KEY.findall(image)):
        found.append("device key")
    return found


def self_test():
    key = b"aB3-_" + b"xY7" * 12 + b"Zz"
    assert len(key) == 43
    public = (b"\xe9\0https://host[:port]/api/iot-ingest\0/api/iot-ingest\0"
              + b"a" * 43 + b"\0" + key[:-1] + b"\0" + key + b"q\0")
    endpoint = b"\0https://website.example.invalid:8443/api/iot-ingest\0"
    assert private_content(public) == []
    assert private_content(public + endpoint) == ["website endpoint"]
    assert private_content(public + b"\0" + key + b"\0") == ["device key"]
    assert private_content(endpoint + key + b"\0") == ["website endpoint", "device key"]
    for name in ("iot_credentials.local.h", "client-01.csv", "Client-A.CSV", "gateway_credentials.json",
                 "gateway_credentials-2.json", "coredump.bin", "coredump-station.bin"):
        assert private_name(name), name
    for name in ("iot_credentials.h", "wiring-rs485.csv", "client.md", "bundle.json", "crash_report.h"):
        assert not private_name(name), name


if __name__ == "__main__":
    if sys.argv[1:] != ["--self-test"]:
        raise SystemExit("Use --self-test. tools/package.py calls the rules.")
    self_test()
    print("PASS: package guard")
