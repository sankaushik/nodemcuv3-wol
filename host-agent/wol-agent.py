#!/usr/bin/env python3
"""wol-agent: tiny HTTP endpoint that lets the NodeMCU remote suspend or power off this machine.

Wake is plain Wake-on-LAN and does not need this agent.

Endpoints (all need  Authorization: Bearer <token>):
  GET  /health    -> 200 {"host", "uptime_s", "version", "dry_run"}
  POST /sleep     -> 202, then `systemctl suspend`  after WOL_AGENT_DELAY seconds
  POST /poweroff  -> 202, then `systemctl poweroff` after WOL_AGENT_DELAY seconds

Configuration comes from environment variables (see wol-agent.env.example):
  WOL_AGENT_TOKEN       required, at least 32 characters
  WOL_AGENT_BIND        IP address to listen on (default 127.0.0.1)
  WOL_AGENT_PORT        TCP port (default 8765)
  WOL_AGENT_ALLOW_FROM  optional comma-separated list of client IPs; empty = any
  WOL_AGENT_DELAY       seconds between reply and action (default 1.5)
  WOL_AGENT_COOLDOWN    seconds during which repeated actions are refused (default 30)
  WOL_AGENT_DRY_RUN     "1" = log the action instead of running it

Standard library only. No pip installs.
"""

from __future__ import annotations

import hmac
import json
import logging
import os
import socket
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

VERSION = "1.0.0"
SYSTEMCTL = "/usr/bin/systemctl"
ACTIONS = {"/sleep": "suspend", "/poweroff": "poweroff"}

log = logging.getLogger("wol-agent")


def env(name: str, default: str | None = None) -> str | None:
    value = os.environ.get(name, default)
    return value.strip() if isinstance(value, str) else value


class Config:
    def __init__(self) -> None:
        token = env("WOL_AGENT_TOKEN", "") or ""
        if len(token) < 32:
            sys.exit("WOL_AGENT_TOKEN must be set and at least 32 characters long")
        self.token = token.encode()
        self.bind = env("WOL_AGENT_BIND", "127.0.0.1")
        self.port = int(env("WOL_AGENT_PORT", "8765"))
        allow = env("WOL_AGENT_ALLOW_FROM", "") or ""
        self.allow_from = {ip.strip() for ip in allow.split(",") if ip.strip()}
        self.delay = float(env("WOL_AGENT_DELAY", "1.5"))
        self.cooldown = float(env("WOL_AGENT_COOLDOWN", "30"))
        self.dry_run = env("WOL_AGENT_DRY_RUN", "0") == "1"


class ActionRunner:
    """Runs suspend/poweroff once, after a short delay, with a cooldown against repeats."""

    def __init__(self, cfg: Config) -> None:
        self.cfg = cfg
        self.lock = threading.Lock()
        self.last_action_at = -1e9

    def schedule(self, verb: str) -> bool:
        with self.lock:
            # BOOTTIME keeps counting while suspended (monotonic does not), so the
            # cooldown measures real time since the last action.
            now = time.clock_gettime(time.CLOCK_BOOTTIME)
            if now - self.last_action_at < self.cfg.cooldown:
                return False
            self.last_action_at = now
        threading.Timer(self.cfg.delay, self._run, args=(verb,)).start()
        return True

    def _run(self, verb: str) -> None:
        cmd = [SYSTEMCTL, verb]
        if self.cfg.dry_run:
            log.warning("DRY RUN: would execute %s", " ".join(cmd))
            return
        log.warning("executing %s", " ".join(cmd))
        try:
            result = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
            if result.returncode != 0:
                log.error("%s failed (%d): %s", verb, result.returncode, result.stderr.strip())
        except Exception as exc:  # noqa: BLE001 - log anything, keep serving
            log.error("%s failed: %s", verb, exc)


def make_handler(cfg: Config, runner: ActionRunner):
    class Handler(BaseHTTPRequestHandler):
        server_version = f"wol-agent/{VERSION}"
        sys_version = ""

        # --- helpers -------------------------------------------------------
        def _send(self, status: int, body: dict) -> None:
            data = json.dumps(body).encode()
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(data)

        def _authorised(self) -> bool:
            client = self.client_address[0]
            if cfg.allow_from and client not in cfg.allow_from:
                log.warning("refused %s %s from %s (not in allow list)", self.command, self.path, client)
                self._send(403, {"error": "forbidden"})
                return False
            header = self.headers.get("Authorization", "")
            supplied = header[7:].encode() if header.startswith("Bearer ") else b""
            if not hmac.compare_digest(supplied, cfg.token):
                log.warning("refused %s %s from %s (bad token)", self.command, self.path, client)
                self._send(401, {"error": "unauthorised"})
                return False
            return True

        def log_message(self, fmt: str, *args) -> None:  # route http.server logs to logging
            log.info("%s %s", self.client_address[0], fmt % args)

        # --- routes --------------------------------------------------------
        def do_GET(self) -> None:
            if self.path != "/health":
                self._send(404, {"error": "not found"})
                return
            if not self._authorised():
                return
            with open("/proc/uptime", encoding="ascii") as fh:
                uptime = int(float(fh.read().split()[0]))
            self._send(200, {
                "host": socket.gethostname(),
                "uptime_s": uptime,
                "version": VERSION,
                "dry_run": cfg.dry_run,
            })

        def do_POST(self) -> None:
            verb = ACTIONS.get(self.path)
            if verb is None:
                self._send(404, {"error": "not found"})
                return
            if not self._authorised():
                return
            # Drain any request body so the client does not see a reset.
            length = int(self.headers.get("Content-Length", "0") or 0)
            if 0 < length <= 4096:
                self.rfile.read(length)
            if not runner.schedule(verb):
                log.warning("refused %s from %s (cooldown)", verb, self.client_address[0])
                self._send(429, {"error": "cooldown"})
                return
            log.warning("accepted %s from %s (in %.1fs%s)", verb, self.client_address[0],
                        cfg.delay, ", dry run" if cfg.dry_run else "")
            self._send(202, {"accepted": verb, "delay_s": cfg.delay, "dry_run": cfg.dry_run})

    return Handler


def serve(cfg: Config) -> None:
    runner = ActionRunner(cfg)
    handler = make_handler(cfg, runner)
    # The bind address may not exist yet at boot or right after resume: retry.
    while True:
        try:
            httpd = ThreadingHTTPServer((cfg.bind, cfg.port), handler)
            break
        except OSError as exc:
            log.warning("cannot bind %s:%d (%s), retrying in 5 s", cfg.bind, cfg.port, exc)
            time.sleep(5)
    httpd.daemon_threads = True
    log.warning("wol-agent %s listening on %s:%d%s%s", VERSION, cfg.bind, cfg.port,
                f", allow-from {sorted(cfg.allow_from)}" if cfg.allow_from else "",
                ", DRY RUN" if cfg.dry_run else "")
    httpd.serve_forever()


def main() -> None:
    logging.basicConfig(level=logging.INFO, format="%(levelname)s %(message)s", stream=sys.stdout)
    serve(Config())


if __name__ == "__main__":
    main()
