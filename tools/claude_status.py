"""Tells Pogo what Claude is doing. Run by Claude Code hooks.

Sends one status word, a short chat number and the time, and every 5 minutes
the two usage limits from Claude's own free /usage command. Never any chat text or name.
Always ends quietly, so it can never disturb Claude when Pogo is off.
"""
import hashlib
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import time
import urllib.parse
import urllib.request

HOST = "pogo.local"
HERE = os.path.dirname(os.path.abspath(__file__))
STATES = {
    "UserPromptSubmit": "working",
    "PostToolUse": "working",
    "PostToolUseFailure": "working",
    "PreToolUse": "waiting",        # only set up for questions to the user
    "PermissionRequest": "waiting",
    "Notification": "waiting",      # only set up for permission and question notices
    "Stop": "done",
    "StopFailure": "error",
    "SessionEnd": "idle",
}


def post(address, path, query):
    url = "http://%s/%s?%s" % (address, path, urllib.parse.urlencode(query))
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    request = urllib.request.Request(url, data=b"", method="POST")
    return json.loads(opener.open(request, timeout=8).read())


def reset_time(line, now):
    """'resets Dec 26, 11:05pm' or 'resets 11:05pm' -> Unix time, 0 if unknown."""
    m = re.search(r"resets (?:([A-Z][a-z]{2}) (\d+)(?:,| at)? )?(\d+)(?::(\d+))?(am|pm)", line)
    if not m:
        return 0
    t = time.localtime(now)
    year, month, day = t.tm_year, t.tm_mon, t.tm_mday
    if m[1]:
        month = "Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split().index(m[1]) + 1
        day = int(m[2])
        if month < t.tm_mon:
            year += 1
    hour = int(m[3]) % 12 + (12 if m[5] == "pm" else 0)
    stamp = time.mktime((year, month, day, hour, int(m[4] or 0), 0, 0, 0, -1))
    if not m[1] and stamp <= now:
        stamp += 86400
    return int(stamp)


def read_usage(text, now):
    five = re.search(r"Current session: (\d+)% used.*", text)
    week = re.search(r"Current week \(all models\): (\d+)% used.*", text)
    if not five or not week:
        return None
    return {"h5": five[1], "h5r": reset_time(five[0], now),
            "wk": week[1], "wkr": reset_time(week[0], now)}


def send_usage(address):
    program = shutil.which("claude")
    if not program:
        return
    result = subprocess.run(
        [program, "-p", "/usage", "--no-session-persistence",
         "--settings", '{"disableAllHooks":true}'],
        stdin=subprocess.DEVNULL, capture_output=True, timeout=30,
        cwd=HERE,
        creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    usage = read_usage(result.stdout.decode("utf-8", "replace"), time.time())
    if usage:
        post(address, "usage", usage)


def kind_of_work(data):
    """One word for what the tool did. Looked up here, only the word is sent."""
    tool = str(data.get("tool_name", ""))
    if not tool:
        return ""
    command = json.dumps(data.get("tool_input", ""))[:4000].lower()
    if re.search(r"visualize|higgsfield|figma|canva", tool, re.I):
        return "designing"
    if tool in ("Bash", "PowerShell") and re.search(
            r"run-jsx|\.jsx|photoshop|illustrator|afterfx|aerender|ffmpeg|magick", command):
        return "designing"
    if re.search(r"websearch|webfetch|browser|chrome|search|query", tool, re.I):
        return "searching"
    if re.search(r"^(read|grep|glob|ls)$|fetch|_get_|_read_|_list_", tool, re.I):
        return "reading"
    return "coding"


def main():
    stamp = int(time.time() * 1000)
    data = json.loads(sys.stdin.buffer.read().decode("utf-8", "replace") or "{}")
    event = data.get("hook_event_name", "")
    state = STATES.get(event)
    if not state:
        return
    # A helper agent that is still busy must not turn "done" back into "working".
    if data.get("agent_id") and state == "working":
        return
    # The answer is finished, but a render or another command still runs.
    if event == "Stop" and data.get("background_tasks"):
        state = "background"
    chat = hashlib.sha256(str(data.get("session_id", "")).encode()).hexdigest()[:8]
    query = {"s": state, "id": chat, "t": stamp}
    if event == "UserPromptSubmit":
        query["new"] = 1
    kind = kind_of_work(data)
    if kind and state == "working":
        query["k"] = kind
    address = socket.getaddrinfo(HOST, 80, socket.AF_INET)[0][4][0]
    if post(address, "claude", query).get("usage"):
        send_usage(address)


try:
    main()
except Exception:
    pass
