"""Compile and execute production C on the host. No third-party Python packages."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
ROOT = Path(__file__).resolve().parents[1]
LEGACY_COMMIT = "6440242"


def run_suite(compiler, name, sources, extra=()):
    out = ROOT / "build" / "tests"
    out.mkdir(parents=True, exist_ok=True)
    exe = out / (name + (".exe" if os.name == "nt" else ""))
    env = dict(os.environ)
    env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
    subprocess.run([compiler, "-std=c99", "-Wall", "-Wextra", "-Werror", "-pedantic", "-O2", "-g",
                    "-I", str(ROOT / "uC"), *extra,
                    *[str(ROOT / s) for s in sources], "-lm", "-o", str(exe)], env=env, check=True)
    subprocess.run([str(exe)], env=env, check=True, timeout=30)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", default=os.environ.get("CC") or shutil.which("gcc") or "C:/Qt/Tools/mingw1120_64/bin/gcc.exe")
    args = parser.parse_args()
    run_suite(args.compiler, "protocol", ["uC/wmv_bus/protocol.c", "tests/protocol_test.c"])
    run_suite(args.compiler, "wmv2-crc", ["uC/wmv_bus/protocol.c", "tests/wmv_update/crc_bus_test.c"],
              ["-DOPENASC_WMV_V2"])
    sequences = ["uC/wmv_bus/protocol.c", "tests/wmv_update/sequence_test.c"]
    run_suite(args.compiler, "wmv2-sequence", sequences, ["-DOPENASC_WMV_V2", "-DWMV_UPDATE_PROTOTYPE"])
    run_suite(args.compiler, "wmv2-sequence-standard", sequences, ["-DOPENASC_WMV_V2"])
    run_suite(args.compiler, "wmv2-scan", ["uC/wmv_bus/protocol.c", "uC/wmv_bus/bus.c", "uC/wmv_bus/bus_ping.c",
              "uC/wmv_bus/discovery.c", "uC/front_panel/bus_scan.c", "tests/wmv_update/bus_scan_test.c"],
              ["-DOPENASC_WMV_V2", "-DDEVICE_TYPE_MAIN_FRONT_UNIT", "-I", str(ROOT / "tests/avr_mock")])
    run_suite(args.compiler, "wmv2-update", ["uC/wmv_bus/protocol.c", "tests/wmv_update/loader_bus.c",
              "uC/bootloader/bus_pages.c", "tests/wmv_update/simulation.c"], ["-DOPENASC_WMV_V2", "-DWMV_UPDATE_PROTOTYPE"])
    run_suite(args.compiler, "wmv-update", ["uC/wmv_bus/protocol.c", "tests/wmv_update/loader_bus.c",
              "uC/bootloader/bus_pages.c", "tests/wmv_update/simulation.c"], ["-DWMV_UPDATE_PROTOTYPE"])
    run_suite(args.compiler, "bus-api", ["uC/wmv_bus/protocol.c", "uC/wmv_bus/bus.c", "tests/bus_api_test.c"])
    run_suite(args.compiler, "bus-api-hold", ["uC/wmv_bus/protocol.c", "uC/wmv_bus/bus.c", "tests/bus_api_test.c"],
              ["-DWMV_UPDATE_PROTOTYPE"])
    run_suite(args.compiler, "bus-api-wmv2", ["uC/wmv_bus/protocol.c", "uC/wmv_bus/bus.c",
              "uC/wmv_bus/discovery.c", "tests/bus_api_test.c"],
              ["-DOPENASC_WMV_V2", "-DWMV_UPDATE_PROTOTYPE", "-I", str(ROOT / "tests/avr_mock")])
    run_suite(args.compiler, "presence", ["uC/wmv_bus/bus_ping.c", "tests/presence_test.c"])
    run_suite(args.compiler, "bus-maintenance", ["uC/wmv_bus/maintenance.c", "tests/bus_maintenance_test.c"])
    run_suite(args.compiler, "serial-link", ["uC/serial_link.c", "tests/serial_link_test.c"])
    run_suite(args.compiler, "bootloader", ["uC/bootloader/update.c", "uC/serial_link.c", "tests/bootloader_test.c"])
    gateway = ["uC/bootloader/general_io.c", "uC/bootloader/bus_pages.c", "uC/bootloader/update.c",
               "uC/wmv_bus/protocol.c", "uC/front_panel/gateway.c"]
    update_flags = ["-DOPENASC_WMV_V2", "-DWMV_UPDATE_PROTOTYPE"]
    run_suite(args.compiler, "group-timing", [*gateway, "tests/wmv_update/driver_timing.c"],
              [*update_flags, "-DOPENASC_GATEWAY", "-DOPENASC_GENERAL_IO=0x10", "-DDRIVER_TIMING_TEST"])
    for profile in range(0x10, 0x18):
        flags = [*update_flags, f"-DOPENASC_GENERAL_IO={profile}"]
        run_suite(args.compiler, f"gateway-{profile:02x}", [*gateway, "tests/wmv_update/gateway_test.c"],
                  [*flags, "-DGATEWAY_TEST_MAIN"])
        run_suite(args.compiler, f"group-{profile:02x}", [*gateway, "tests/wmv_update/group_gateway_test.c"], flags)
        run_suite(args.compiler, f"genio-loader-{profile:02x}", ["uC/bootloader/general_io.c",
                  "uC/bootloader/bus_pages.c", "uC/bootloader/update.c", "tests/wmv_update/general_io_test.c"],
                  [f"-DOPENASC_GENERAL_IO={profile}"])
    master_flags = [*update_flags, "-DOPENASC_GENERAL_IO=0x10", "-DTEST_MASTER_DRIVER"]
    run_suite(args.compiler, "master-timing", [*gateway, "tests/wmv_update/driver_timing.c"],
              [*master_flags, "-DOPENASC_GATEWAY", "-DDRIVER_TIMING_TEST"])
    run_suite(args.compiler, "master-gateway", [*gateway, "tests/wmv_update/gateway_test.c"],
              [*master_flags, "-DGATEWAY_TEST_MAIN"])
    run_suite(args.compiler, "master-group", [*gateway, "tests/wmv_update/group_gateway_test.c"], master_flags)
    run_suite(args.compiler, "master-transport", ["uC/wmv_bus/protocol.c",
              "tests/wmv_update/general_io_transport_test.c"],
              ["-DOPENASC_WMV_V2", "-DOPENASC_WMV_BOOT", "-DBUS_RX_QUEUE_SIZE=1", "-DBUS_TX_QUEUE_SIZE=1",
               "-DOPENASC_GENERAL_IO=0x10"])
    run_suite(args.compiler, "genio-transport", ["uC/wmv_bus/protocol.c",
              "tests/wmv_update/general_io_transport_test.c"],
              ["-DOPENASC_WMV_V2", "-DOPENASC_WMV_BOOT", "-DBUS_RX_QUEUE_SIZE=1", "-DBUS_TX_QUEUE_SIZE=1"])
    run_suite(args.compiler, "genio-app", ["uC/wmv_bus/protocol.c", "uC/wmv_bus/bus.c",
              "uC/wmv_bus/bus_ping.c", "tests/wmv_update/general_io_app_test.c"],
              ["-I", str(ROOT / "tests/avr_mock"), "-I", str(ROOT / "uC/rotator"),
               *update_flags, "-DOPENASC_GENERAL_IO=0x12", "-DWMV_MODEL=0x12", "-DDEVICE_TYPE_GENERAL_IO"])
    for board in ("FW_FRONT", "FW_MOTHERBOARD"):
        run_suite(args.compiler, "loader-"+board, ["uC/bootloader/loader.c", "uC/bootloader/update.c", "tests/loader_test.c"], ["-DBOARD="+board])
    run_suite(args.compiler, "serial-link-front", ["uC/serial_link.c", "tests/serial_link_test.c"], ["-DSL_PAYLOAD_MAX=15"])
    run_suite(args.compiler, "sequencer", ["uC/front_panel/ptt_engine.c", "tests/sequencer_test.c"])
    run_suite(args.compiler, "events", ["uC/event_queue.c", "tests/events_test.c"])
    run_suite(args.compiler, "display-views", ["uC/front_panel/view_model.c", "tests/view_model_test.c"])
    run_suite(args.compiler, "remote-stream", ["uC/front_panel/remote_stream.c", "tests/remote_stream_test.c"])
    run_suite(args.compiler, "frame-recovery", ["uC/front_panel/remote_stream.c", "uC/serial_link.c", "uC/wmv_bus/protocol.c", "tests/frame_recovery_test.c"])
    run_suite(args.compiler, "ethernet", ["uC/front_panel/net_engine.c", "uC/front_panel/remote_stream.c", "tests/net_engine_test.c"])
    run_suite(args.compiler, "ethernet-dual", ["uC/front_panel/net_engine.c", "uC/front_panel/remote_stream.c", "tests/net_dual_test.c"])
    run_suite(args.compiler, "motherboard", ["uC/motherboard/controller.c", "uC/motherboard/ps2_decoder.c", "tests/motherboard_test.c"])
    run_suite(args.compiler, "storage", ["uC/front_panel/eeprom_m24.c", "uC/front_panel/ds1307.c", "tests/storage_test.c"])
    run_suite(args.compiler, "cat-stream", ["uC/front_panel/cat_stream.c", "tests/cat_stream_test.c"])
    run_suite(args.compiler, "setup-stream", ["uC/front_panel/setup_stream.c", "tests/setup_stream_test.c"])
    mock = ["-I", str(ROOT / "tests/avr_mock")]
    passive = ["uC/wmv_bus/"+unit+".c" for unit in ("protocol", "bus", "bus_ping", "discovery", "passive_hold")]
    for profile in range(0x20, 0x2a):
        flags = [*update_flags, f"-DOPENASC_GENERAL_IO={profile}"]
        run_suite(args.compiler, f"group-{profile:02x}", [*gateway, "tests/wmv_update/group_gateway_test.c"], flags)
        run_suite(args.compiler, f"meter-loader-{profile:02x}",
                  ["uC/wmv_bus/protocol.c", "tests/wmv_update/meter_loader_test.c"],
                  [*mock, *flags, "-DE2END=1023", "-DFLASHEND=32767", "-DRAMEND=2143"])
    passive_flags = [*mock, *update_flags, "-DOPENASC_PASSIVE_HOLD"]
    run_suite(args.compiler, "passive-gateway",
              [*passive, "uC/front_panel/gateway.c", "tests/wmv_update/passive_gateway_test.c"],
              [*passive_flags, "-DE2END=1023", "-DDEVICE_TYPE_POWERMETER_PICKUP"])
    for name, flags in [
        ("v1", ["-DE2END=1023", "-DDEVICE_TYPE_POWERMETER_PICKUP"]),
        ("v2", ["-DE2END=1023", "-DDEVICE_TYPE_POWERMETER_PICKUP_V2"]),
        ("bench", ["-DE2END=4095", "-DDEVICE_TYPE_ROTATOR_UNIT_RS232", "-DOPENASC_RS232_BENCH"])]:
        run_suite(args.compiler, "passive-"+name, [*passive, "tests/wmv_update/passive_hold_test.c"],
                  [*passive_flags, *flags])
    for model in ("MAIN_FRONT_UNIT", "DRIVER_UNIT_V2", "ROTATOR_UNIT_RS232", "POWERMETER_PICKUP"):
        run_suite(args.compiler, "wmv2-isr-"+model, ["uC/wmv_bus/protocol.c", "uC/wmv_bus/bus_usart.c",
                  "tests/avr_adapter_test.c"], [*mock, "-DOPENASC_WMV_V2", "-DDEVICE_TYPE_"+model,
                  "-DCLOCK_FREQ_LOW" if model=="ROTATOR_UNIT_RS232" else "-DCLOCK_FREQ_HIGH"])
    run_suite(args.compiler, "wmv-maintenance", ["uC/front_panel/rotator_commands.c", "uC/front_panel/output_routes.c", "uC/front_panel/route_codec.c",
              "uC/front_panel/ptt_engine.c", "uC/driver_unit_v2/control.c", "uC/wmv_bus/protocol.c",
              "uC/wmv_bus/bus_ping.c", "tests/wmv_update/interlock.c", "tests/wmv_update/interlock_test.c"],
              [*mock, "-DWMV_UPDATE_PROTOTYPE"])
    run_suite(args.compiler, "inband-handoff", ["uC/support_op/controller.c", "uC/support_op/ext_control.c", "tests/inband_handoff_test.c"], mock)
    run_suite(args.compiler, "finnpa-presets", ["uC/amplifiers/finnpa/ctrl_board/presets.c", "tests/finnpa_presets_test.c"], mock)
    run_suite(args.compiler, "finnpa-uart", ["uC/amplifiers/finnpa/ctrl_board/usart.c", "tests/finnpa_uart_test.c"], mock)
    finnpa = ["uC/amplifiers/finnpa/ctrl_board/"+s+".c" for s in ("controller", "presets", "ext_control", "motor_control")]
    run_suite(args.compiler, "finnpa", finnpa+["tests/finnpa_test.c"], mock)
    run_suite(args.compiler, "finnpa-hold", finnpa+["tests/finnpa_test.c"], [*mock, "-DWMV_UPDATE_PROTOTYPE"])
    run_suite(args.compiler, "finnpa-bus", finnpa+["uC/wmv_bus/protocol.c", "uC/wmv_bus/bus.c",
              "uC/wmv_bus/bus_ping.c", "uC/wmv_bus/discovery.c", "tests/finnpa_bus_test.c"],
              [*mock, "-DDEVICE_TYPE_AMP_CTRL_BOARD2", "-DOPENASC_WMV_V2"])
    finnpa_flags = [*mock, *update_flags, "-DDEVICE_TYPE_AMP_CTRL_BOARD2", "-DOPENASC_FINNPA_HOLD",
                    "-DE2END=4095", "-DBUS_RX_QUEUE_SIZE=8", "-DBUS_TX_QUEUE_SIZE=12"]
    run_suite(args.compiler, "finnpa-maintenance", [*passive, *finnpa, "tests/finnpa_maintenance_test.c"], finnpa_flags)
    run_suite(args.compiler, "finnpa-gateway", [*passive, *finnpa, "uC/front_panel/gateway.c",
              "tests/wmv_update/passive_gateway_test.c"], finnpa_flags)
    run_suite(args.compiler, "amplifier-presets", ["uC/front_panel/amplifier_presets.c", "tests/amplifier_presets_test.c"], mock)
    run_suite(args.compiler, "avr-finnpa-adapter", ["uC/wmv_bus/protocol.c", "uC/wmv_bus/bus_usart.c", "tests/avr_adapter_test.c"], [*mock, "-DDEVICE_TYPE_AMP_CTRL_BOARD2"])

    run_suite(args.compiler, "bus-ascii", ["uC/wmv_bus/bus_ascii_cmd.c", "tests/bus_ascii_test.c"], mock)
    rotor_state = ["tests/rotator_state_test.c", "uC/qpn/source/qepn.c", "uC/qpn/source/qfn.c", "uC/qpn/source/qfn_init.c"]
    rotor_flags = [*mock, "-I", str(ROOT/"uC/qpn/include"), "-I", str(ROOT/"uC/rotator/sj2w"),
                   "-I", str(ROOT/"uC/rotator"), "-include", str(ROOT/"tests/qpn_host.h"), "-DQ_PARAM_SIZE=2", "-DQF_MAX_ACTIVE=1"]
    run_suite(args.compiler, "rotator-state", rotor_state, rotor_flags)
    run_suite(args.compiler, "rotator-hold", rotor_state, [*rotor_flags, "-DWMV_UPDATE_PROTOTYPE",
              "-DOPENASC_GENERAL_IO=0x14", "-DDEVICE_TYPE_ROTATOR_UNIT"])
    run_suite(args.compiler, "sensor-telemetry", ["tests/sensor_telemetry_test.c"])
    for rotor in range(3):
        serial_rotor = ["tests/rotator_serial_service_test.c", "uC/rotator_rs232/usart.c", "uC/rotator_rs232/rotor_protocol.c"]
        serial_flags = [*mock, f"-DROTATOR={rotor}", "-DBUS_BASE_ADDR=10"]
        run_suite(args.compiler, f"serial-admission-{rotor}",
                  ["tests/wmv_update/serial_hold_test.c", "uC/front_panel/gateway.c", "uC/wmv_bus/protocol.c",
                   "uC/wmv_bus/bus.c", "uC/wmv_bus/bus_ping.c", *serial_rotor[1:]],
                  [*serial_flags, *update_flags, "-DDEVICE_TYPE_ROTATOR_UNIT_RS232",
                   f"-DOPENASC_GENERAL_IO={0x15+rotor}", f"-DWMV_MODEL={0x15+rotor}"])
        run_suite(args.compiler, f"rotator-service-{rotor}", serial_rotor, serial_flags)
        run_suite(args.compiler, f"rotator-hold-{rotor}", serial_rotor, [*serial_flags, "-DWMV_UPDATE_PROTOTYPE"])
    pa_sources = ["tests/pa_controller_test.c", "uC/general_io/sk3w_power_amp_ctrl/controller.c",
                  "uC/qpn/source/qepn.c", "uC/qpn/source/qfn.c", "uC/qpn/source/qfn_init.c"]
    pa_flags = [*mock, "-I", str(ROOT/"uC/qpn/include"), "-I", str(ROOT/"uC/general_io/sk3w_power_amp_ctrl"),
                "-include", str(ROOT/"tests/qpn_host.h")]
    run_suite(args.compiler, "pa-controller", pa_sources, pa_flags)
    run_suite(args.compiler, "pa-hold", pa_sources, [*pa_flags, "-DWMV_UPDATE_PROTOTYPE"])
    power_filter = "uC/powermeter/power_filter.c"
    v1_input = [power_filter, "uC/powermeter/sensor_unit/input.c"]
    run_suite(args.compiler, "sensor-math", [*v1_input, "tests/sensor_math_test.c"], mock)
    run_suite(args.compiler, "sensor-v1-acquisition", [*v1_input, "uC/powermeter/sensor_unit/sampling.c",
              "uC/powermeter/sensor_unit/a2d.c", "tests/sensor_v1_sampling_test.c"], mock)
    v2_input = [power_filter, "uC/powermeter/sensor_unit_v2/input.c"]
    v2_flags = [*mock, "-DDEVICE_TYPE_POWERMETER_PICKUP_V2", "-DPICKUP_UNIT_ID_2"]
    run_suite(args.compiler, "sensor-v2-math", [*v2_input, "tests/sensor_v2_test.c"], v2_flags)
    run_suite(args.compiler, "sensor-v2-acquisition", [*v2_input, "uC/powermeter/sensor_unit_v2/sampling.c",
              "uC/powermeter/sensor_unit_v2/ads1115.c", "tests/sensor_v2_sampling_test.c"], v2_flags)
    run_suite(args.compiler, "sensor-adc", ["uC/powermeter/sensor_unit_v2/ads1115.c", "tests/ads1115_test.c"])
    run_suite(args.compiler, "peripheral-eeprom", ["uC/misc/eeprom.c", "tests/peripheral_eeprom_test.c"], [*mock, "-I", str(ROOT/"tests/eeprom_mock")])
    run_suite(args.compiler, "ethernet-service", ["uC/front_panel/ethernet.c", "uC/front_panel/net_engine.c", "uC/front_panel/remote_stream.c", "tests/ethernet_service_test.c"], mock)
    run_suite(args.compiler, "controller-remote", ["uC/front_panel/controller_remote.c", "tests/controller_remote_test.c"], mock)
    run_suite(args.compiler, "panel-status", ["uC/front_panel/panel_status.c", "tests/panel_status_test.c"], mock)
    run_suite(args.compiler, "amplifier-bus-policy", ["uC/wmv_bus/bus.c", "uC/wmv_bus/protocol.c", "uC/front_panel/bus_service.c", "tests/amplifier_bus_policy_test.c"], mock)
    run_suite(args.compiler, "internal-uart", ["uC/internal_comm.c", "uC/serial_link.c", "tests/internal_uart_test.c"], [*mock, "-DINTERNAL_COMM_TX_QUEUE_SIZE=3", "-DINTERNAL_COMM_RX_QUEUE_SIZE=3"])
    run_suite(args.compiler, "driver-unit", ["uC/driver_unit_v2/control.c", "uC/wmv_bus/protocol.c", "uC/wmv_bus/bus_ping.c", "tests/driver_unit_test.c"], mock)
    run_suite(args.compiler, "driver-restore", ["uC/driver_unit_v2/control.c", "uC/wmv_bus/protocol.c",
              "uC/wmv_bus/bus_ping.c", "tests/wmv_update/driver_restore_test.c"],
              [*mock, "-fpack-struct", "-DWMV_UPDATE_PROTOTYPE", "-DOPENASC_GENERAL_IO=0x10"])
    switching = ["uC/front_panel/output_routes.c", "uC/front_panel/route_codec.c", "uC/front_panel/ptt_engine.c",
                 "uC/driver_unit_v2/control.c", "uC/motherboard/controller.c", "uC/wmv_bus/protocol.c",
                 "uC/wmv_bus/bus_ping.c", "uC/serial_link.c", "tests/switching_integration_test.c"]
    for name, options in (("switching-integration", mock), ("wmv2-switching", [*mock, "-DOPENASC_WMV_V2"])):
        run_suite(args.compiler, name, switching, options)
        modes = ["startup", "startup-no-ping", "startup-wmv-failure", "startup-uart-failure"]
        if name == "wmv2-switching":
            modes.extend(["expired-ptt", "invalid-output"])
        for mode in modes:
            subprocess.run([str(ROOT / "build/tests" / (name+".exe" if os.name == "nt" else name)),
                            mode], check=True, timeout=30)
    run_suite(args.compiler, "remote-control", ["uC/front_panel/remote_control.c", "tests/remote_control_test.c"], mock)
    run_suite(args.compiler, "rotator-commands", ["uC/front_panel/rotator_commands.c", "tests/rotator_commands_test.c"])
    run_suite(args.compiler, "rotator-heading", ["tests/rotator_heading_math_test.c"])
    run_suite(args.compiler, "rotator-serial", ["uC/rotator_rs232/rotor_protocol.c", "tests/rotator_serial_test.c"])
    run_suite(args.compiler, "rotary-encoder", ["uC/front_panel/rotary_encoder.c", "tests/rotary_encoder_test.c"], mock)
    run_suite(args.compiler, "keyboard", ["uC/motherboard/keyboard.c", "uC/motherboard/ps2_decoder.c", "tests/keyboard_test.c"], mock)
    run_suite(args.compiler, "radio-interface", ["uC/front_panel/radio_interface.c", "uC/front_panel/cat_stream.c", "uC/front_panel/cat_preamp.c", "uC/front_panel/cat_power.c", "uC/front_panel/powermeter.c", "tests/radio_interface_test.c"], mock)
    run_suite(args.compiler, "eeprom-records", ["uC/front_panel/eeprom.c", "tests/eeprom_records_test.c"], mock)
    application = ["uC/front_panel/application.c", "uC/front_panel/amplifier_presets.c", "uC/front_panel/sequencer.c",
                   "uC/front_panel/ptt_engine.c", "uC/front_panel/event_handler.c", "uC/wmv_bus/bus_ping.c",
                   "tests/application_test.c", "uC/front_panel/errors.c"]
    run_suite(args.compiler, "application", application, mock)
    run_suite(args.compiler, "application-maintenance", application, [*mock, "-DWMV_UPDATE_PROTOTYPE"])
    run_suite(args.compiler, "application-wmv2", application, [*mock, "-DOPENASC_WMV_V2", "-DWMV_UPDATE_PROTOTYPE"])
    run_suite(args.compiler, "leds", ["uC/front_panel/led_control.c", "tests/led_test.c"], mock)
    run_suite(args.compiler, "inputs", ["uC/front_panel/input_actions.c", "uC/front_panel/rotary_encoder.c", "tests/input_actions_test.c"], mock)
    run_suite(args.compiler, "station-status", ["uC/front_panel/station_status.c", "uC/wmv_bus/bus_ping.c", "tests/station_status_test.c"], mock)
    run_suite(args.compiler, "runtime", ["uC/front_panel/runtime.c", "uC/event_queue.c", "tests/runtime_test.c"], [*mock, "-DEVENT_LIST_SIZE=0"])
    gateway_flags = [*mock, "-DOPENASC_UPDATES", "-DOPENASC_GATEWAY", "-DOPENASC_WMV_V2", "-DWMV_UPDATE_PROTOTYPE"]
    run_suite(args.compiler, "shutdown", ["uC/front_panel/shutdown.c", "uC/front_panel/ptt_engine.c", "tests/shutdown_test.c"], gateway_flags)
    for mode in ["timeout", "setup", "restart", "restart-setup", "restart-failure", "live-setup", "live-setup-failure", "preamp-restore", "preamp-timeout"]:
        subprocess.run([str(ROOT / "build/tests" / ("shutdown.exe" if os.name == "nt" else "shutdown")), mode], check=True, timeout=30)
    run_suite(args.compiler, "cat-power", ["uC/front_panel/cat_power.c", "tests/cat_power_test.c"], mock)
    run_suite(args.compiler, "frequency-display", ["uC/front_panel/frequency_display.c", "tests/frequency_display_test.c"], mock)
    run_suite(args.compiler, "cat-preamp", ["uC/front_panel/usart.c", "uC/front_panel/cat_stream.c", "uC/front_panel/cat_preamp.c", "tests/cat_preamp_test.c"], mock)
    run_suite(args.compiler, "front-uart", ["uC/front_panel/usart.c", "uC/front_panel/cat_stream.c", "tests/front_uart_test.c"], mock)
    run_suite(args.compiler, "cat-liveness", ["uC/front_panel/usart.c", "uC/front_panel/radio_interface.c", "uC/front_panel/cat_stream.c", "uC/front_panel/cat_preamp.c", "uC/front_panel/cat_power.c", "uC/front_panel/powermeter.c", "tests/cat_liveness_test.c"], mock)
    run_suite(args.compiler, "setup-integration", ["uC/front_panel/computer_interface.c", "uC/front_panel/setup_stream.c", "tests/computer_interface_test.c"], mock)
    upgrade_entry = ["uC/front_panel/computer_interface.c", "uC/front_panel/setup_stream.c", "tests/computer_interface_test.c"]
    run_suite(args.compiler, "upgrade-entry", upgrade_entry, [*mock, "-DOPENASC_UPDATES"])
    run_suite(args.compiler, "gateway-upgrade-entry", upgrade_entry, gateway_flags)
    run_suite(args.compiler, "gateway-port", ["uC/wmv_bus/protocol.c", "uC/front_panel/gateway.c",
              "tests/wmv_update/gateway_port_test.c"], gateway_flags)
    run_suite(args.compiler, "configuration", ["uC/front_panel/configuration.c", "uC/front_panel/route_codec.c", "tests/configuration_test.c"], mock)
    configurator_frames = sorted((ROOT / "build/tests/configurator-frames").glob("*.bin"))
    if configurator_frames:
        subprocess.run([str(ROOT / "build/tests" / ("configuration.exe" if os.name == "nt" else "configuration")),
                        *map(str, configurator_frames)], check=True, timeout=30)
    run_suite(args.compiler, "powermeter", ["uC/front_panel/powermeter.c", "tests/powermeter_test.c"], mock)
    run_suite(args.compiler, "graphics", ["uC/front_panel/glcd.c", "uC/front_panel/fonts.c", "tests/glcd_test.c"], mock)
    run_suite(args.compiler, "lcd-driver", ["uC/front_panel/ks0108.c", "tests/lcd_driver_test.c"], mock)
    run_suite(args.compiler, "submenus", ["uC/front_panel/sub_menu.c", "uC/front_panel/output_routes.c", "uC/front_panel/route_codec.c", "tests/submenu_test.c"], mock)
    run_suite(args.compiler, "menus", ["uC/front_panel/menu.c", "uC/front_panel/powermeter.c", "tests/menu_test.c"], mock)
    run_suite(args.compiler, "routing-integration", ["uC/front_panel/amplifier_presets.c", "uC/front_panel/antenna_ctrl.c", "uC/front_panel/antenna_actions.c", "uC/front_panel/rotator_commands.c", "uC/front_panel/band_ctrl.c", "uC/front_panel/sub_menu.c", "uC/front_panel/output_routes.c", "uC/front_panel/route_codec.c", "uC/front_panel/powermeter.c", "uC/front_panel/remote_control.c", "uC/front_panel/remote_stream.c", "tests/routing_integration_test.c"], mock)
    run_suite(args.compiler, "display-integration", ["uC/front_panel/display_handler.c", "uC/front_panel/view_model.c", "uC/front_panel/powermeter.c", "uC/front_panel/glcd.c", "uC/front_panel/fonts.c", "uC/event_queue.c", "tests/display_handler_test.c"], [*mock, "-Wno-old-style-declaration"])
    run_suite(args.compiler, "avr-adapter", ["uC/wmv_bus/protocol.c", "uC/wmv_bus/bus_usart.c", "tests/avr_adapter_test.c"], [*mock, "-DDEVICE_TYPE_MAIN_FRONT_UNIT"])
    run_suite(args.compiler, "avr-driver-adapter", ["uC/wmv_bus/protocol.c", "uC/wmv_bus/bus_usart.c", "tests/avr_adapter_test.c"], [*mock, "-DDEVICE_TYPE_DRIVER_UNIT_V2"])
    for name, definitions in [
        ("io", ["DEVICE_TYPE_GENERAL_IO"]),
        ("rotator", ["DEVICE_TYPE_ROTATOR_UNIT", "CLOCK_FREQ_LOW"]),
        ("rs232", ["DEVICE_TYPE_ROTATOR_UNIT_RS232", "CLOCK_FREQ_LOW"]),
        ("sensor", ["DEVICE_TYPE_POWERMETER_PICKUP"]),
        ("sensor-v2", ["DEVICE_TYPE_POWERMETER_PICKUP_V2"])]:
        run_suite(args.compiler, "avr-"+name+"-adapter", ["uC/wmv_bus/protocol.c", "uC/wmv_bus/bus_usart.c", "tests/avr_adapter_test.c"], [*mock, *["-D"+value for value in definitions]])
    reference = ROOT / "build/reference"
    for path in ["wmv_bus/bus.c", "wmv_bus/bus.h", "wmv_bus/bus_commands.h", "wmv_bus/bus_ping.h", "wmv_bus/bus_usart.h", "wmv_bus/global.h", "queue.c", "queue.h", "global.h", "driver_unit_v2/main.h"]:
        target = reference / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(subprocess.check_output(["git", "show", f"{LEGACY_COMMIT}:uC/{path}"], cwd=ROOT))
    # Legacy code has intentional GNU extensions and warnings. Only this oracle
    # translation unit is compiled without the new code's warning policy.
    obj = ROOT / "build/tests/legacy.o"
    env = dict(os.environ)
    env["PATH"] = str(Path(args.compiler).parent) + os.pathsep + env.get("PATH", "")
    subprocess.run([args.compiler, "-std=gnu99", "-fgnu89-inline", "-w", "-O2", *mock,
                    "-I", str(reference), "-I", str(ROOT / "uC"), "-c", str(ROOT / "tests/legacy_test.c"), "-o", str(obj)], env=env, check=True)
    run_suite(args.compiler, "legacy", ["uC/wmv_bus/protocol.c", "build/reference/queue.c"], ["-Wno-error", str(obj)])
    # Omit only unrelated startup/sensor/interrupt loops. The original command,
    # GPIO and TX/RX function bodies are compiled without any substitutions.
    driver_source = subprocess.check_output(["git", "show", f"{LEGACY_COMMIT}:uC/driver_unit_v2/main.c"], cwd=ROOT)
    spans = [(b"void activate_output(", b"/*! \\brief Checks the ping queue"),
             (b"unsigned char get_ptt_interlock_input(", b"/*! \\brief Retrieve the temperature"),
             (b"void bus_parse_message(", b"/*! \\brief Read the external DIP-switch.")]
    (reference / "driver_unit_v2/handlers.inc").write_bytes(b"\n\n".join(
        driver_source[driver_source.index(start):driver_source.index(end)] for start, end in spans))
    driver_obj = ROOT / "build/tests/legacy-driver.o"
    subprocess.run([args.compiler, "-std=gnu99", "-fgnu89-inline", "-w", "-O2", *mock,
                    "-I", str(reference), "-I", str(ROOT / "uC"), "-c", str(ROOT / "tests/legacy_driver_adapter.c"),
                    "-o", str(driver_obj)], env=env, check=True)
    run_suite(args.compiler, "legacy-driver", ["uC/front_panel/output_routes.c", "uC/front_panel/route_codec.c",
              "uC/motherboard/controller.c", "uC/wmv_bus/protocol.c", "build/reference/queue.c", "tests/legacy_driver_test.c"],
              [*mock, str(driver_obj)])
