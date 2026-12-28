"""Put a new version on GitHub, so Pogo takes it by itself.

Usage: python tools/pogo_publish.py "What is new"      (--dry = make and check it, publish nothing)
Commit your work first. This makes the version number one higher, builds the version without
Wi-Fi details, looks for private data in it, signs it and pushes pogo-fixes and pogo-release.
The key is private/sign_key.pem, only on this PC. If it is lost: delete include/sign_key.h,
run this with --dry for a new key, and send that version once with pogo_update.py.
"""
import base64
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec

ROOT = Path(__file__).resolve().parent.parent
KEY = ROOT / "private/sign_key.pem"
PUBLIC = ROOT / "include/sign_key.h"
VERSION = ROOT / "include/version.h"
CODE_BRANCH, RELEASE_BRANCH = "pogo-fixes", "pogo-release"
PIO = Path.home() / ".platformio/penv/Scripts/pio.exe"


def git(*args, data=None):
    r = subprocess.run(["git", *args], cwd=ROOT, input=data, capture_output=True)
    if r.returncode:
        sys.exit(f"git {args[0]} failed: {r.stderr.decode(errors='replace').strip()}")
    return r.stdout.decode().strip()


def signing_key():
    if KEY.exists():
        return serialization.load_pem_private_key(KEY.read_bytes(), None)
    if PUBLIC.exists():
        sys.exit("private/sign_key.pem is missing. Read the top of this file.")
    key = ec.generate_private_key(ec.SECP256R1())
    KEY.parent.mkdir(exist_ok=True)
    KEY.write_bytes(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8,
                                      serialization.NoEncryption()))
    der = key.public_key().public_bytes(serialization.Encoding.DER,
                                        serialization.PublicFormat.SubjectPublicKeyInfo)
    rows = ["  " + ", ".join(f"0x{b:02x}" for b in der[i:i + 16]) + "," for i in range(0, len(der), 16)]
    PUBLIC.write_text("// The public half of the signing key (tools/pogo_publish.py). It may be seen by everybody.\n"
                      "#pragma once\n\nconst uint8_t kSignKey[] = {\n" + "\n".join(rows) + "\n};\n")
    return key


def private_words():
    words = set()
    for name in ("secrets.h", "new_wifi.h", "ota_password.h"):
        f = ROOT / "include" / name
        if f.exists():
            code = re.sub(r"^\s*//.*$", "", f.read_text(encoding="utf-8"), flags=re.M)
            words |= {w for w in re.findall(r'"([^"]+)"', code) if len(w) > 2 and not w.endswith(".h")}
    if not words:
        sys.exit("No private words found to look for. Is include/secrets.h there?")
    return words


def manifest(key, version, data, notes):
    sha = hashlib.sha256(data).hexdigest()
    text = f"pogo {version} {len(data)} {sha} {notes}"
    sig = key.sign(text.encode(), ec.ECDSA(hashes.SHA256()))
    key.public_key().verify(sig, text.encode(), ec.ECDSA(hashes.SHA256()))
    return json.dumps({"version": version, "size": len(data), "sha256": sha, "notes": notes,
                       "sig": base64.b64encode(sig).decode()}, indent=1).encode()


def main():
    dry = "--dry" in sys.argv
    notes = " ".join(a for a in sys.argv[1:] if not a.startswith("--")).strip()
    if not notes or len(notes) > 120 or not notes.isascii() or not notes.isprintable():
        sys.exit('Say what is new in plain letters, up to 120: pogo_publish.py "New phone screens"')
    key = signing_key()
    old = VERSION.read_text()
    version = int(re.search(r"POGO_VERSION (\d+)", old)[1]) + 1
    if not dry:
        if git("branch", "--show-current") != CODE_BRANCH:
            sys.exit(f"Go to the branch {CODE_BRANCH} first.")
        if git("status", "--porcelain"):
            sys.exit("Commit your changes first.")

    new = old.replace(f"POGO_VERSION {version - 1}", f"POGO_VERSION {version}")
    VERSION.write_text(new, newline="\n")
    done = False
    try:
        print(f"Building version {version}")
        r = subprocess.run([str(PIO), "run", "-e", "release"], cwd=ROOT, capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stdout[-1500:] + r.stderr[-3000:])
        data = (ROOT / ".pio/build/release/firmware.bin").read_bytes()
        for word in private_words():
            if word.encode() in data:
                sys.exit("STOP: private data is in the version. Nothing was published.")
        info = manifest(key, version, data, notes)
        out = ROOT / ".pio/release"
        out.mkdir(exist_ok=True)
        (out / "pogo.json").write_bytes(info)
        (out / f"pogo-{version}.bin").write_bytes(data)
        print(f"Version {version}: {len(data)} bytes, signed, no private data inside")
        if dry:
            return

        git("add", "include/version.h")
        git("commit", "-m", f"Pogo version {version}: {notes}")
        done = True
        files = {"pogo.json": info, f"pogo-{version}.bin": data}
        tree = "".join(f"100644 blob {git('hash-object', '-w', '--stdin', data=d)}\t{n}\n" for n, d in files.items())
        tree = git("mktree", data=tree.encode())
        # The release branch holds only the newest version, each one is a commit on top of the last.
        have = git("ls-remote", "origin", f"refs/heads/{RELEASE_BRANCH}").split()
        if have:
            git("fetch", "origin", RELEASE_BRANCH)
        commit = git("commit-tree", tree, *(["-p", have[0]] if have else []), "-m", f"Pogo version {version}: {notes}")
        git("push", "--atomic", "origin", CODE_BRANCH, f"{commit}:refs/heads/{RELEASE_BRANCH}")
        print("On GitHub. Pogo takes it within 6 hours, or at once with the button on http://pogo.local")
    finally:
        if not done:
            VERSION.write_text(old, newline="\n")


if __name__ == "__main__":
    main()
