"""Send a new version to Pogo over Wi-Fi.

Usage: build first (pio run), then: python tools/pogo_update.py
The password is read from include/ota_password.h, it is never shown.
"""
import hashlib
import hmac
import http.client
import json
import re
import socket
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HOST = "pogo.local"


def ask(path="/more.json", timeout=4):
    try:
        c = http.client.HTTPConnection(HOST, 80, timeout=timeout)
        c.request("GET", path)
        return json.loads(c.getresponse().read())
    except (OSError, ValueError, http.client.HTTPException):
        return None


def send(data, password):
    """Returns Pogo's last word: "ok" or the reason why not."""
    with socket.create_connection((HOST, 3232), timeout=20) as s:
        f = s.makefile("rb")
        hello = f.readline().decode().split()
        if len(hello) != 2 or hello[0] != "POGO":
            return " ".join(hello) or "no answer"
        head = f"{len(data):08x}{hashlib.sha256(data).hexdigest()}"
        proof = hmac.new(password.encode(), (hello[1] + head).encode(), hashlib.sha256).hexdigest()
        s.sendall((head + proof).encode())
        answer = f.readline().decode().strip()
        if answer != "GO":
            return answer
        shown = -1
        for i in range(0, len(data), 8192):
            s.sendall(data[i:i + 8192])
            quarter = i * 4 // len(data)
            if quarter != shown:
                shown = quarter
                print(f"{quarter * 25}%")
        return f.readline().decode().strip() or "no answer"


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    firmware = Path(args[0]) if args else ROOT / ".pio/build/esp32dev/firmware.bin"
    data = firmware.read_bytes()
    app = data[0xB0:0xB8].hex()                      # the same fingerprint as "app" in /more.json
    found = re.search(r'OTA_PASSWORD "([^"]+)"', (ROOT / "include/ota_password.h").read_text())
    password = "not-the-password-of-pogo" if "--wrong" in sys.argv else found[1]

    before = ask()
    if not before:
        sys.exit("Pogo does not answer. Is it on, and on the same Wi-Fi?")
    print(f"Pogo runs {before.get('app')} in {before.get('slot')}, sending {app}, {len(data)} bytes")
    if before.get("app") == app:
        sys.exit("This version is on Pogo already.")

    start = time.time()
    for attempt in range(1, 5):
        try:
            answer = send(data, password)
            break
        except OSError as e:
            why = (ask() or {}).get("lastUpdate", "Pogo does not answer")
            print(f"Try {attempt}: the connection broke ({type(e).__name__}, Pogo says: {why})")
            time.sleep(5)
    else:
        sys.exit("Not sent. Pogo keeps the version it has. Try again later.")
    if answer != "ok":
        sys.exit(f"Refused: {answer}. Pogo keeps the version it has.")
    print(f"Sent in {time.time() - start:.0f} s, Pogo restarts")

    trial = False
    while time.time() - start < 420:
        time.sleep(2)
        now = ask()
        if not now:
            continue
        if now.get("app") == app:
            if not now.get("trial"):
                print(f"Done. The new version runs in {now.get('slot')} and is marked as good.")
                return
            if not trial:
                trial = True
                print("The new version is on trial")
        elif time.time() - start > 20 and now.get("app") == before.get("app"):
            sys.exit("The new version did not work. Pogo went back to the version before.")
    sys.exit("No clear answer after 7 minutes, look at Pogo.")


if __name__ == "__main__":
    main()
