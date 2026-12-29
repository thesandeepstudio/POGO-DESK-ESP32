"""Tells Pogo every minute that the PC is on, so Pogo can go to Home mode when it is off.

Sends an empty message, no data about the PC or the user. Says nothing when Pogo
does not answer. Run: pythonw pc_heartbeat.py [address]   (default pogo.local)
"""
import socket
import sys
import time
import urllib.request

HOST = sys.argv[1] if len(sys.argv) > 1 else "pogo.local"
opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))

# Only one copy: a second one cannot take the same local port and stops here.
lock = socket.socket()
try:
    lock.bind(("127.0.0.1", 47653))
except OSError:
    sys.exit()

address = HOST          # the last one that worked: the name is not always found


def sign():
    global address
    try:
        address = socket.gethostbyname(HOST)
    except OSError:
        pass
    try:
        request = urllib.request.Request("http://%s/pc" % address, data=b"", method="POST")
        opener.open(request, timeout=5).close()
        return True
    except Exception:
        return False


while True:
    # Weak Wi-Fi can lose one: three tries, so Pogo does not think the PC is off.
    for _ in range(3):
        if sign():
            break
        time.sleep(5)
    time.sleep(60)
