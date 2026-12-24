$ErrorActionPreference = 'Stop'
$taskRoot = Split-Path -Parent $PSScriptRoot
$testOut = Join-Path $taskRoot 'tmp'
New-Item -ItemType Directory -Force -Path $testOut | Out-Null
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_energy.cpp') (Join-Path $taskRoot 'firmware/src/oled_frames.cpp') -o (Join-Path $testOut 'test_energy.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_energy.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_storage_probe.cpp') -o (Join-Path $testOut 'test_storage_probe.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_storage_probe.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_storage_inspect.cpp') -o (Join-Path $testOut 'test_storage_inspect.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_storage_inspect.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_crash_report.cpp') -o (Join-Path $testOut 'test_crash_report.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_crash_report.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_rtc_bus_policy.cpp') -o (Join-Path $testOut 'test_rtc_bus_policy.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_rtc_bus_policy.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/test/arduino_stub') -I (Join-Path $taskRoot 'firmware/lib/FortMeter/src') (Join-Path $taskRoot 'firmware/test/test_debug_sketch.cpp') (Join-Path $taskRoot 'firmware/lib/FortMeter/src/ModbusMaster.cpp') -o (Join-Path $testOut 'test_debug_sketch.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_debug_sketch.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/test/arduino_stub') -I (Join-Path $taskRoot 'firmware/lib/FortMeter/src') -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_diagnostics.cpp') (Join-Path $taskRoot 'firmware/lib/FortMeter/src/ModbusMaster.cpp') -o (Join-Path $testOut 'test_diagnostics.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_diagnostics.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/test/arduino_stub') -I (Join-Path $taskRoot 'firmware/include') -I (Join-Path $taskRoot 'firmware/lib/FortMeter/src') (Join-Path $taskRoot 'firmware/test/test_random_input.cpp') -o (Join-Path $testOut 'test_random_input.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_random_input.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_power_lora.cpp') -o (Join-Path $testOut 'test_power_lora.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_power_lora.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_meter_mode.cpp') -o (Join-Path $testOut 'test_meter_mode.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_meter_mode.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_ntp_carry.cpp') -o (Join-Path $testOut 'test_ntp_carry.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_ntp_carry.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_request_clock.cpp') -o (Join-Path $testOut 'test_request_clock.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_request_clock.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_clock_step.cpp') -o (Join-Path $testOut 'test_clock_step.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_clock_step.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -O2 -std=c++17 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') -I (Join-Path $taskRoot 'firmware/lib/FortMeter/src') (Join-Path $taskRoot 'firmware/test/test_clock_trust.cpp') -o (Join-Path $testOut 'test_clock_trust.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_clock_trust.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_ntp_server.cpp') -o (Join-Path $testOut 'test_ntp_server.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_ntp_server.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/test/network_stub') -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_network.cpp') (Join-Path $taskRoot 'firmware/src/enterprise_station.cpp') -o (Join-Path $testOut 'test_network.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_network.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_heap_admission.cpp') -o (Join-Path $testOut 'test_heap_admission.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_heap_admission.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_uplink_policy.cpp') -o (Join-Path $testOut 'test_uplink_policy.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_uplink_policy.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_pending_hours.cpp') -o (Join-Path $testOut 'test_pending_hours.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_pending_hours.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_hourly_files.cpp') -o (Join-Path $testOut 'test_hourly_files.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_hourly_files.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_storage_faults.cpp') -o (Join-Path $testOut 'test_storage_faults.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_storage_faults.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_nvs_guard.cpp') -o (Join-Path $testOut 'test_nvs_guard.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_nvs_guard.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_uart_history.cpp') -o (Join-Path $testOut 'test_uart_history.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_uart_history.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_uplink_cursor.cpp') -o (Join-Path $testOut 'test_uplink_cursor.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_uplink_cursor.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') -I (Join-Path $taskRoot 'firmware/.pio/libdeps/heltec_v3/ArduinoJson/src') (Join-Path $taskRoot 'firmware/test/test_server_answer.cpp') -o (Join-Path $testOut 'test_server_answer.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_server_answer.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=gnu++17 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/test/uplink_stub') -I (Join-Path $taskRoot 'firmware/include') -I (Join-Path $taskRoot 'firmware/lib/FortMeter/src') -isystem (Join-Path $taskRoot 'firmware/.pio/libdeps/heltec_v3/ArduinoJson/src') (Join-Path $taskRoot 'firmware/test/test_uplink_answers.cpp') -o (Join-Path $testOut 'test_uplink_answers.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Push-Location $taskRoot
& (Join-Path $testOut 'test_uplink_answers.exe')
$answersExit = $LASTEXITCODE
Pop-Location
if ($answersExit -ne 0) { exit $answersExit }
& g++ -std=gnu++17 -O2 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/test/soak_stub') -I (Join-Path $taskRoot 'firmware/test/uplink_stub') -I (Join-Path $taskRoot 'firmware/include') -I (Join-Path $taskRoot 'firmware/lib/FortMeter/src') -isystem (Join-Path $taskRoot 'firmware/.pio/libdeps/heltec_v3/ArduinoJson/src') (Join-Path $taskRoot 'firmware/test/test_uplink_soak.cpp') (Join-Path $taskRoot 'firmware/src/flow_archive.cpp') (Join-Path $taskRoot 'firmware/src/gas_trend_archive.cpp') -o (Join-Path $testOut 'test_uplink_soak.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_uplink_soak.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_iot_contract.cpp') -o (Join-Path $testOut 'test_iot_contract.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_iot_contract.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_gas_trend_store.cpp') -o (Join-Path $testOut 'test_gas_trend_store.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_gas_trend_store.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_lora_app_payload.cpp') -o (Join-Path $testOut 'test_lora_app_payload.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_lora_app_payload.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_adaptive_lora_store.cpp') -o (Join-Path $testOut 'test_adaptive_lora_store.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_adaptive_lora_store.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& g++ -std=c++11 -Wall -Wextra -Werror -I (Join-Path $taskRoot 'firmware/include') (Join-Path $taskRoot 'firmware/test/test_adaptive_lora_sender.cpp') -o (Join-Path $testOut 'test_adaptive_lora_sender.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $testOut 'test_adaptive_lora_sender.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& python (Join-Path $taskRoot 'tools/check_lora.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& python (Join-Path $taskRoot 'tools/check_adaptive_lora.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& python (Join-Path $taskRoot 'tools/package_guard.py') --self-test
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& python (Join-Path $taskRoot 'tools/build_fonts.py') --check
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& python (Join-Path $taskRoot 'tools/check_adaptive_lora.py') --self-test
exit $LASTEXITCODE
