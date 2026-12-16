#!/usr/bin/env python3
"""Bounded checks of staged additions; never prints credential values.

This is a local guardrail, not a guarantee that a repository contains no secrets.
"""
from pathlib import PurePosixPath
import re
import subprocess
import sys

MAX_FILE = 100 * 1024 * 1024
EXAMPLE = re.compile(rb"(?i)^(?:test[-_ ]?only|example|your_|replace_|<|\$\{|%|not-configured)")
LITERAL = re.compile(
    rb"(?i)[\"']?(?:password|passwd|api_key|apikey|client_secret|access_token|refresh_token|wifi_password)"
    rb"[\"']?\s*[=:]\s*[\"']([^\"'\r\n]{5,})[\"']")
TOKEN = re.compile(rb"(?:gh[pousr]_[A-Za-z0-9]{20,}|github_pat_[A-Za-z0-9_]{30,}|AKIA[0-9A-Z]{16})")
KEY = re.compile(rb"-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----")


def private_path(path):
    p = PurePosixPath(path)
    if path.endswith("/test/data/sample_logbook.adi"):
        return False  # Explicitly synthetic checked-in fixture.
    if p.name == ".env.example":
        return False
    return (any(part in {"build", "managed_components", ".venv", "__pycache__", ".vscode"}
                or part.startswith("build-") for part in p.parts)
            or p.name in {"sdkconfig", "sdkconfig.old", "secrets.h"}
            or p.name == ".env" or p.name.startswith(".env.")
            or p.suffix.lower() in {".adi", ".adif", ".db", ".sqlite", ".sqlite3",
                                    ".log", ".pem", ".key", ".p12", ".pfx"}
            or ".sqlite3-" in p.name or "coredump" in p.name.lower())


def secret_reason(path, data):
    if KEY.search(data):
        return "private key material"
    if TOKEN.search(data):
        return "credential token pattern"
    for match in LITERAL.finditer(data):
        value = match.group(1)
        if EXAMPLE.match(value) or value.lower() in {b"password", b"username", b"example"}:
            continue
        return "possible hard-coded credential (value withheld)"
    return None


def self_test():
    assert private_path("firmware/LSAS/build/MissionControl.bin")
    assert private_path("firmware/LSAS/backend/.env")
    assert private_path("firmware/LSAS/backend/history.sqlite3")
    assert private_path("firmware/LSAS/private.adi")
    assert not private_path("firmware/LSAS/backend/.env.example")
    assert not private_path("firmware/LSAS/test/data/sample_logbook.adi")
    assert not private_path("firmware/LSAS/dependencies.lock")
    assert not private_path("firmware/LSAS/sdkconfig.defaults.panel")
    assert secret_reason("source.c", b'password="' + b"actual-looking-secret" + b'"')
    assert secret_reason("config.json", b'{"api_key":"' + b"actual-looking-secret" + b'"}')
    assert secret_reason("source", b"ghp_" + b"x" * 36)
    assert secret_reason("source", b"-----BEGIN " + b"PRIVATE KEY-----")
    assert not secret_reason("test", b'password="Test-only-Passw0rd!"')
    print("PASS: staged-content guard checks")


def main():
    if sys.argv[1:] == ["--self-test"]:
        self_test()
        return
    root = subprocess.check_output(["git", "rev-parse", "--show-toplevel"], text=True).strip()
    names = subprocess.check_output(["git", "diff", "--cached", "--name-only",
                                     "--diff-filter=ACMR", "-z"], cwd=root).split(b"\0")
    failures = []
    checked = 0
    # One Git process keeps a large artwork baseline quick to inspect. Each blob
    # is consumed separately; never hold the whole staged tree in memory.
    with subprocess.Popen(["git", "cat-file", "--batch"], cwd=root,
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as blobs:
        for raw in filter(None, names):
            path = raw.decode()
            checked += 1
            if private_path(path) or b"\n" in raw:
                failures.append((path, "generated/private path or unsupported newline in name"))
                continue
            blobs.stdin.write(b":" + raw + b"\n")
            blobs.stdin.flush()
            header = blobs.stdout.readline().split()
            if len(header) != 3 or header[1] != b"blob":
                raise SystemExit("Could not inspect staged blob; nothing committed")
            size = int(header[2])
            if size > MAX_FILE:
                failures.append((path, "exceeds 100 MiB; document an external asset workflow"))
                remaining = size
                while remaining:
                    remaining -= len(blobs.stdout.read(min(65536, remaining)))
            else:
                data = blobs.stdout.read(size)
                if b"\0" not in data[:8192]:
                    reason = secret_reason(path, data)
                    if reason:
                        failures.append((path, reason))
            assert blobs.stdout.read(1) == b"\n"
        blobs.stdin.close()
        if blobs.wait():
            raise SystemExit("Git staged-content inspection failed")
    for path, reason in failures:
        print(f"BLOCKED: {path}: {reason}", file=sys.stderr)
    if failures:
        raise SystemExit(1)
    print(f"PASS: {checked} staged files; no blocked paths, oversized files or detected credential literals")


if __name__ == "__main__":
    main()
