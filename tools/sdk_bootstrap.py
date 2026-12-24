"""Build the pinned SDK once in a shared cache, then reuse its verified configuration."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

def switched_off(custom_sdkconfig):
    """Names of the options that custom_sdkconfig sets to n."""
    if isinstance(custom_sdkconfig,(list,tuple)):
        custom_sdkconfig="\n".join(str(item) for item in custom_sdkconfig)
    return [line.strip()[:-2] for line in custom_sdkconfig.splitlines() if line.strip().endswith("=n")]

def ensure_sdk(env,repository):
    project=Path(env.subst("$PROJECT_DIR"))
    keys=["platform","board","board_build.extra_flags","framework","custom_sdkconfig","custom_component_add","board_build.arduino.memory_type","board_build.memory_type","board_build.psram_type","board_build.flash_mode","board_upload.flash_size","board_upload.maximum_size","board_build.partitions","build_flags","build_unflags"]
    options={key:env.GetProjectOption(key,None) for key in keys}
    options={key:value for key,value in options.items() if value is not None}
    # The standalone sketch and logger share the board and TLS allocator.
    options["board_build.partitions"]="heltec_8mb.csv"
    config_files = ("sdkconfig.defaults", f"sdkconfig.{env.subst('$PIOENV')}")
    config="[platformio]\ndefault_envs = heltec_v3\n\n[env:heltec_v3]\n"
    for key,value in options.items():
        if isinstance(value,(list,tuple)):
            value="\n".join(str(item) for item in value)
        config+=key+" = "+str(value).replace("\n","\n  ")+"\n"
    key=hashlib.sha256(config.encode()).hexdigest()[:16]
    core=Path(env.subst("$PROJECT_CORE_DIR"))
    cache=core/"midea-sdk-cache"/key/"firmware"
    if " " in str(cache.resolve()):
        raise RuntimeError("The SDK cache needs a path without spaces. Set PLATFORMIO_CORE_DIR to a space-free directory.")
    cache.mkdir(parents=True,exist_ok=True)
    sdk=Path(env.PioPlatform().get_package_dir("framework-arduinoespressif32-libs"))
    variant=options.get("board_build.arduino.memory_type","qio_qspi")
    files=[sdk/"sdkconfig",sdk/"esp32s3"/variant/"include/sdkconfig.h",sdk/"esp32s3/lib/libmbedx509.a",sdk/"esp32s3/lib/libwpa_supplicant.a"]
    def hashes():
        return {str(path.relative_to(sdk)):hashlib.sha256(path.read_bytes()).hexdigest() for path in files if path.exists()}
    # Inspect the compiled SDK, not sdkconfig.defaults: mutually exclusive
    # Kconfig choices can silently retain their old enabled member.
    def verify_sdk():
        header_path=files[1]
        if not header_path.is_file():
            raise RuntimeError("Verified SDK header missing: re-run managed Core bootstrap")
        header=header_path.read_text(encoding="utf-8")
        required={
            "CONFIG_MBEDTLS_HAVE_TIME_DATE",
            "CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS",
            "CONFIG_ESPTOOLPY_FLASHSIZE_8MB",
            "CONFIG_MBEDTLS_CERTIFICATE_BUNDLE",
            "CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_DEFAULT_FULL",
            "CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC",
        }
        flags={name for name in required if ("#define "+name+" 1\n") in header}
        missing=sorted(required-flags)
        forbidden=["CONFIG_ESP_WIFI_DISABLE_KEY_USAGE_CHECK",
                   "CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC", "CONFIG_SPIRAM"]
        # An option that the project switches off, but that another one selects
        # again, stays on without a message.
        forbidden+=switched_off(options.get("custom_sdkconfig",""))
        forbidden=[name for name in forbidden if ("#define "+name+" 1\n") in header]
        if missing or forbidden:
            raise RuntimeError("Compiled Heltec SDK configuration invalid. "
                               f"Missing {missing}; forbidden enabled {forbidden}.")
    stamp=cache/"verified-sdk.json"
    ready=False
    if stamp.exists() and all((cache/name).is_file() for name in config_files):
        try:
            expected=json.loads(stamp.read_text())
            ready=len(expected)==len(files) and hashes()==expected
        except (OSError,ValueError):
            ready=False
    if not ready:
        print("Building the certificate-validating ESP32 SDK in a shared cache without spaces. This first build can take several minutes.",flush=True)
        (cache/"platformio.ini").write_text(config,encoding="utf-8")
        (cache/"src").mkdir(exist_ok=True)
        (cache/"src/main.cpp").write_text('#include <Arduino.h>\n#ifndef CONFIG_MBEDTLS_HAVE_TIME_DATE\n#error "Certificate dates must be verified"\n#endif\nvoid setup(){}\nvoid loop(){delay(1);}\n',encoding="utf-8")
        shutil.copyfile(repository/"firmware/heltec_8mb.csv",cache/"heltec_8mb.csv")
        shutil.copyfile(repository/"firmware/sdk-dependencies.lock",cache/"dependencies.lock")
        # A changed global SDK must be rebuilt instead of trusting stale local metadata.
        (cache/"sdkconfig.defaults").unlink(missing_ok=True)
        result=subprocess.run([sys.executable,"-m","platformio","run","-d",str(cache)])
        if result.returncode:
            raise RuntimeError("SDK bootstrap failed. The production application has not been replaced.")
        verify_sdk()
        values=hashes()
        if len(values)!=len(files):
            raise RuntimeError("Compiled SDK provenance files are missing")
        stamp.write_text(json.dumps(values,indent=2)+"\n",encoding="utf-8")
    verify_sdk()
    for name in config_files:
        shutil.copyfile(cache/name,project/name)
    print("PASS: verified Heltec SDK cache, certificate date checks and internal TLS allocator",flush=True)
