#!/usr/bin/env python3
import json
import os
from http import HTTPStatus
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT_DIR = Path(__file__).resolve().parent
STATE_FILE = ROOT_DIR / "backend" / "logs" / "state.json"
DOCTOR_QUEUE_FILE = ROOT_DIR / "backend" / "logs" / "doctor_alerts.queue"
LAST_GOOD_STATE = {"generatedAt": 0, "patients": [], "alerts": [], "logs": []}


class BridgeHandler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(ROOT_DIR), **kwargs)

    def do_GET(self):
        if self.path == "/":
            self.send_response(HTTPStatus.FOUND)
            self.send_header("Location", "/frontend/index.html")
            self.end_headers()
            return

        if self.path == "/api/state":
            self._handle_state()
            return

        return super().do_GET()

    def do_POST(self):
        if self.path == "/api/doctor-alert":
            self._handle_doctor_alert()
            return

        self.send_error(HTTPStatus.NOT_FOUND, "Unknown API endpoint")

    def _handle_state(self):
        global LAST_GOOD_STATE
        if not STATE_FILE.exists():
            payload = LAST_GOOD_STATE
        else:
            try:
                payload = json.loads(STATE_FILE.read_text(encoding="utf-8"))
                LAST_GOOD_STATE = payload
            except json.JSONDecodeError:
                payload = LAST_GOOD_STATE

        encoded = json.dumps(payload).encode("utf-8")
        self.send_response(HTTPStatus.OK)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(encoded)))
        self.end_headers()
        self.wfile.write(encoded)

    def _handle_doctor_alert(self):
        try:
            content_length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            content_length = 0

        raw = self.rfile.read(content_length) if content_length > 0 else b"{}"

        try:
            data = json.loads(raw.decode("utf-8"))
        except json.JSONDecodeError:
            self.send_error(HTTPStatus.BAD_REQUEST, "Invalid JSON")
            return

        patient_id = int(data.get("patientId", 0))
        doctor = str(data.get("doctor", "Doctor")).strip() or "Doctor"
        note = str(data.get("note", "Attend immediately")).strip() or "Attend immediately"

        if patient_id <= 0:
            self.send_error(HTTPStatus.BAD_REQUEST, "patientId must be > 0")
            return

        DOCTOR_QUEUE_FILE.parent.mkdir(parents=True, exist_ok=True)
        safe_doctor = doctor.replace("|", " ")
        safe_note = note.replace("|", " ")
        with DOCTOR_QUEUE_FILE.open("a", encoding="utf-8") as queue:
            queue.write(f"{patient_id}|{safe_doctor}|{safe_note}\n")

        response = json.dumps({"ok": True}).encode("utf-8")
        self.send_response(HTTPStatus.OK)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(response)))
        self.end_headers()
        self.wfile.write(response)


if __name__ == "__main__":
    port = int(os.environ.get("ICU_BRIDGE_PORT", "8080"))
    server = ThreadingHTTPServer(("0.0.0.0", port), BridgeHandler)
    print(f"Bridge server running at http://localhost:{port}/")
    server.serve_forever()
