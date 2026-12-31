"""Offline GuppyScreen simulator screenshots. See --help."""

import argparse, asyncio, json, os, shutil, subprocess, tempfile
from pathlib import Path
from PIL import Image
from websockets.asyncio.server import serve
from websockets.exceptions import ConnectionClosed

HERE = Path(__file__).resolve().parent
SRC = HERE.parents[1]
args = argparse.ArgumentParser(description=__doc__)
args.add_argument("out", type=Path, help="Output screenshot (.png)")
args.add_argument("taps", nargs="*", help="Touch coordinates as x,y separated by spaces")
args.add_argument("--theme", help="Theme config name without .json suffix")
args.add_argument("--binary", type=Path, default=SRC / "build/bin/guppyscreen")
args.add_argument("--printing", action="store_true")
args.add_argument("--delay", type=float, default=0.6)
args.add_argument("--paused", action="store_true")
a = args.parse_args()
a.printing = a.printing or a.paused
status = {
    "extruder": {"temperature": 24.4, "target": 0, "power": 0},
    "extruder1": {"temperature": 25.3, "target": 0, "power": 0},
    "heater_bed": {"temperature": 23.4, "target": 0, "power": 0},
    "toolhead": {
        "homed_axes": "xyz",
        "position": [80, 65, 8, 0],
        "extruder": "extruder",
        "max_velocity": 200,
        "max_accel": 2000,
    },
    "bed_mesh": {
        "profile_name": "default",
        "probed_matrix": [[round((x-3)*0.03+(y-3)*0.012+(x-y)**2*0.002, 3)
                           for x in range(7)] for y in range(7)],
        "profiles": {name: {"mesh_params": {"algo": "bicubic", "min_x": 10, "max_x": 210,
                                             "min_y": 10, "max_y": 210, "tension": 0.2}}
                     for name in ("default", "PEI")},
    },
    "motion_report": {"live_velocity": 85 if a.printing and not a.paused else 0},
    "fan": {"speed": 0},
    "webhooks": {"state": "ready", "state_message": "Printer is ready"},
    "gcode_move": {
        "gcode_position": [80, 65, 8, 0],
        "homing_origin": [0, 0, 0, 0],
        "speed_factor": 1.0,
        "extrude_factor": 1.0,
    },
    "configfile": {
        "settings": {
            "printer": {"max_velocity": 200, "max_accel": 2000},
            "extruder": {"max_temp": 260},
            "extruder1": {"max_temp": 260},
            "heater_bed": {"max_temp": 110},
        }
    },
    "virtual_sdcard": {"progress": 0.43 if a.printing else 0, "is_active": a.printing},
    "print_stats": {
        "state": "printing" if a.printing else "standby",
        "filename": "IDEX_test.gcode" if a.printing else "",
        "print_duration": 430 if a.printing else 0,
    },
    "gcode_macro T0": {},
    "gcode_macro T1": {},
    "gcode_macro PARK": {},
}
if a.printing:
    status["print_stats"]["info"] = {"current_layer": 40, "total_layer": 112}
    if a.paused:
        status["print_stats"]["state"] = "paused"
    status["extruder"].update(temperature=210.1, target=210)
    status["heater_bed"].update(temperature=59.9, target=60)
# Synthetic cooling curves exercise the real Moonraker history callback.
import math
responses = {
    "server.temperature_store": {
        k: {"temperatures": [status[k]["temperature"] +
            (0 if a.printing else delta * math.exp(-i / 66) * (1-i/299)) for i in range(300)]}
        for k, delta in [("extruder", 180), ("extruder1", 133), ("heater_bed", 40)]
    },
    "printer.objects.list": {"objects": list(status)},
    "machine.device_power.devices": {"devices": []},
    "server.files.roots": [],
    "server.files.metadata": {
        "size": 60500,
        "modified": 1700000000,
        "estimated_time": 1000,
        "thumbnails": [],
    },
    "server.files.list": [{"path": "IDEX_test.gcode", "modified": 1700000000, "size": 60500}],
    "server.database.get_item": {"value": {}},
    "printer.info": {"hostname": "Creator Pro 2", "state": "ready"},
    "server.info": {"components": [], "klippy_connected": True, "klippy_state": "ready"},
    "printer.gcode.help": {"G28": "Home axes", "T0": "Tool 0", "T1": "Tool 1"},
    "printer.objects.subscribe": {"status": status, "eventtime": 10},
    "printer.objects.query": {"status": status, "eventtime": 10},
}
ready = asyncio.Event()


async def handle(ws):
    try:
        async for msg in ws:
            req = json.loads(msg)
            m = req["method"]
            if m not in responses:
                print("Mocked:", req)
            await ws.send(
                json.dumps({"jsonrpc": "2.0", "id": req["id"], "result": responses.get(m, "ok")})
            )
            if m == "printer.objects.subscribe":
                ready.set()
    except ConnectionClosed:
        pass


async def run(t):
    async with serve(handle, "127.0.0.1", 0, compression=None) as server:
        port = server.sockets[0].getsockname()[1]
        name = "Creator Pro 2"
        sensors = [
            {"display_name": label, "id": id, "color": color, "controllable": True}
            for label, id, color in [
                ("Extruder 0", "extruder", "red"),
                ("Extruder 1", "extruder1", "blue"),
                ("Bed", "heater_bed", "purple"),
            ]
        ]
        pr = {
            "moonraker_host": "127.0.0.1",
            "moonraker_port": port,
            "moonraker_api_key": False,
            "log_level": "debug",
            "monitored_sensors": sensors,
            "fans": [{"id": "fan", "display_name": "Fan"}],
        }
        config = {
            "log_path": str(t / "guppy.log"),
            "thumbnail_path": str(t),
            "wpa_supplicant": str(t / "wlan0"),
            "default_printer": name,
            "printers": {name: pr},
        }
        if a.theme:
            config["theme"] = a.theme
        (t / "guppyconfig.json").write_text(json.dumps(config))
        shutil.copytree(SRC / "themes", t / "themes")
        shutil.copy(a.binary, t / "guppyscreen")
        subprocess.run(
            [
                os.environ.get("CC", "cc"),
                "-O2",
                "-shared",
                "-fPIC",
                str(HERE / "capture.c"),
                "-o",
                str(t / "capture.so"),
                "-ldl",
            ],
            check=True,
        )
        env = dict(
            os.environ,
            SDL_VIDEODRIVER="dummy",
            SDL_RENDER_DRIVER="software",
            LD_PRELOAD=str(t / "capture.so"),
        )
        with open(a.out.with_suffix(".log"), "w") as logs:
            proc = await asyncio.create_subprocess_exec(
                str(t / "guppyscreen"), cwd=t, env=env, stdout=logs, stderr=logs
            )
            try:
                for _ in range(600):
                    if proc.returncode is not None:
                        raise RuntimeError(
                            f"GuppyScreen exited {proc.returncode}. Check {a.out.with_suffix('.log')}"
                        )
                    log = t / "guppy.log"
                    if (
                        ready.is_set()
                        and log.exists()
                        and "done init" in log.read_text(errors="replace")
                    ):
                        break
                    await asyncio.sleep(0.05)
                else:
                    raise TimeoutError(
                        f"Printer initialization timed out. Check {a.out.with_suffix('.log')}"
                    )
                await asyncio.sleep(a.delay)
                for tap in a.taps:
                    x, y = map(int, tap.split(","))
                    (t / "touch.tmp").write_text(f"{x} {y}")
                    (t / "touch.tmp").replace(t / "touch")
                    await asyncio.sleep(0.12 + a.delay)
                    if (t / "touch").exists():
                        raise RuntimeError("Tap skipped")
                if proc.returncode is not None:
                    raise RuntimeError(f"GuppyScreen exited {proc.returncode}")
                Image.open(t / "latest.bmp").convert("RGB").save(a.out)
                print(a.out)
            finally:
                if proc.returncode is None:
                    proc.kill()
                await proc.wait()


if __name__ == "__main__":
    if a.out.suffix.lower() != ".png":
        args.error("Output path must end in .png")
    a.out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp)))
