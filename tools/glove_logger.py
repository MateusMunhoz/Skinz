"""Record CS2 Game State Integration events and manually observed glove visibility."""

import argparse
import configparser
import ctypes
from ctypes import wintypes
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import socket
import threading
import time
import uuid


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_CFG = Path(r"C:\Steam\steamapps\common\Counter-Strike Global Offensive\game\csgo\cfg")
PORT = 32973
CONFIG_NAME = "gamestate_integration_glove_observations.cfg"
CONFIG = f'''"Glove observation logger"
{{
    "uri" "http://127.0.0.1:{PORT}/glove-observations"
    "timeout" "2.0"
    "buffer" "0.1"
    "throttle" "0.1"
    "heartbeat" "5.0"
    "data"
    {{
        "provider" "1"
        "map" "1"
        "round" "1"
        "player_id" "1"
        "player_state" "1"
    }}
}}
'''


def install_config(directory):
    path = directory / CONFIG_NAME
    try:
        with path.open("x", encoding="ascii") as file:
            file.write(CONFIG)
    except FileExistsError:
        if path.read_text(encoding="ascii") != CONFIG:
            raise ValueError(f"A different configuration already exists at {path}")


def glove_presets():
    result = {}
    for build in ("local", "remote"):
        path = ROOT / f"build-{build}/bin/Release/OfflineSkins.ini"
        try:
            raw = path.read_bytes()
            encoding = "utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
            config = configparser.ConfigParser(interpolation=None, strict=False)
            config.read_string(raw.decode(encoding))
            fields = ("enabled", "knifedefinition", "paint", "wear", "seed")
            result[build] = {
                team: {key: config[section].get(key) for key in fields}
                for team, section in (("CT", "Weapon60000"), ("T", "T_Weapon60000"))
                if config.has_section(section)
            }
        except (OSError, UnicodeError, configparser.Error) as error:
            result[build] = {"read_error": type(error).__name__}
    return result


def summarize(payload):
    def section(parent, key):
        value = parent.get(key)
        return value if isinstance(value, dict) else {}

    if not isinstance(payload, dict) or not isinstance(payload.get("provider"), dict):
        raise ValueError("Missing provider")
    game_map = section(payload, "map")
    player = section(payload, "player")
    provider_id = payload["provider"].get("steamid")
    player_id = player.get("steamid")
    view = "unknown"
    if provider_id and player_id:
        view = "self" if provider_id == player_id else "spectating"
    health = section(player, "state").get("health")
    return {
        "map": game_map.get("name"), "map_phase": game_map.get("phase"),
        "round_index": game_map.get("round"), "round_phase": section(payload, "round").get("phase"),
        "view": view, "view_team": player.get("team"), "activity": player.get("activity"),
        "view_alive": health > 0 if type(health) is int else None,
    }


class Timeline:
    def __init__(self, file):
        self.file = file
        self.start = time.monotonic()
        self.last_packet = None
        self.state = None
        self.lock = threading.Lock()
        self.write("start", saved_presets=glove_presets())

    def write(self, event, **data):
        record = {"utc": datetime.now(timezone.utc).isoformat(timespec="milliseconds"),
                  "elapsed_ms": round((time.monotonic() - self.start) * 1000), "event": event, **data}
        self.file.write(json.dumps(record, ensure_ascii=True) + "\n")
        self.file.flush()

    def receive(self, payload):
        state = summarize(payload)
        with self.lock:
            now = time.monotonic()
            gap = None if self.last_packet is None else now - self.last_packet
            if state != self.state or (gap is not None and gap > 15):
                self.write("game_state", state=state, packet_gap_ms=None if gap is None else round(gap * 1000))
            self.state = state
            self.last_packet = now

    def mark(self, visibility):
        with self.lock:
            age = None if self.last_packet is None else round((time.monotonic() - self.last_packet) * 1000)
            self.write("observation", gloves=visibility, last_game_state=self.state,
                       last_packet_age_ms=age, saved_presets=glove_presets())


class Receiver(BaseHTTPRequestHandler):
    def do_POST(self):
        if self.path != "/glove-observations":
            self.send_error(404)
            return
        try:
            size = int(self.headers.get("Content-Length", "0"))
            if not 0 < size <= 262144:
                self.send_error(413)
                return
            self.connection.settimeout(2)
            self.server.timeline.receive(json.loads(self.rfile.read(size)))
        except (ValueError, OSError, RecursionError):
            self.send_error(400)
            return
        self.send_response(204)
        self.end_headers()

    def log_message(self, *args):
        pass


class LocalServer(HTTPServer):
    allow_reuse_address = False

    def server_bind(self):
        if hasattr(socket, "SO_EXCLUSIVEADDRUSE"):
            self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        super().server_bind()

    def get_request(self):
        connection, address = super().get_request()
        connection.settimeout(2)
        return connection, address


def run(cfg_dir, output_dir):
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    hotkeys = [(1, 0x77, "missing"), (2, 0x78, "visible"), (3, 0x79, "stop")]
    registered = []
    with LocalServer(("127.0.0.1", PORT), Receiver) as server:
        try:
            for key_id, vk, _ in hotkeys:
                # MOD_CONTROL | MOD_ALT | MOD_NOREPEAT
                if not user32.RegisterHotKey(None, key_id, 0x4003, vk):
                    raise OSError(f"Ctrl+Alt+F{vk - 0x70 + 1} is already in use or unavailable")
                registered.append(key_id)
            install_config(cfg_dir)
            output_dir.mkdir(parents=True, exist_ok=True)
            stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
            path = output_dir / f"gloves-{stamp}-{uuid.uuid4().hex[:6]}.jsonl"
            with path.open("x", encoding="utf-8") as file:
                timeline = server.timeline = Timeline(file)
                thread = threading.Thread(target=server.serve_forever, daemon=True)
                thread.start()
                try:
                    print(f"Recording to {path}\nCtrl+Alt+F8 = missing, F9 = visible, F10 = stop (hold Ctrl+Alt for all).", flush=True)
                    actions = {key_id: action for key_id, _, action in hotkeys}
                    msg = wintypes.MSG()
                    while True:
                        while user32.PeekMessageW(ctypes.byref(msg), None, 0x0312, 0x0312, 1):
                            action = actions.get(msg.wParam)
                            if action == "stop":
                                return
                            if action:
                                timeline.mark(action)
                                print(f"Marked gloves {action}", flush=True)
                        time.sleep(0.05)
                finally:
                    server.shutdown()
                    thread.join()
                    timeline.write("stop")
        finally:
            for key_id in registered:
                user32.UnregisterHotKey(None, key_id)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cfg-dir", type=Path, default=DEFAULT_CFG)
    parser.add_argument("--output-dir", type=Path, default=ROOT / "logs/gloves")
    args = parser.parse_args()
    try:
        run(args.cfg_dir, args.output_dir)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Glove logger: {error}\n")
    except KeyboardInterrupt:
        pass
