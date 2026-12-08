#!/usr/bin/env python3
"""
Local test helper for Batch 1 Scenario 3A (corrupt / restore a test Bot account password).

Supports both bnetd storage backends:
  1. Plain-file backend (default, currently active in D:\\War3Server\\conf\\bnetd.conf:
     storage_path = "file:mode=plain;dir=D:/Qt/workspace/War3Server/run/var/users;...").
     Modifies both "BNET\\acct\\verifier" (used by War3 SRP 0x53 login) and
     "BNET\\acct\\passhash1" so login deterministically fails with 0x02 (密码错误).
  2. SQLite backend (--sqlite <db_path>, e.g. when bnetd.conf uses sql:mode=sqlite3;prefix=pvpgn_).
     Updates acct_passhash1 (and acct_verifier if present) in table pvpgn_BNET.

Security / hygiene:
  - Never prints password hashes or SRP verifiers to stdout/stderr.
  - Stores backups under C:\\War3Build\\b1-test-backup\\ (outside all git repos).
"""

import argparse
import json
import os
import re
import shutil
import sqlite3
import sys
from pathlib import Path

DEFAULT_BNETD_CONF = r"D:\War3Server\conf\bnetd.conf"
DEFAULT_PLAIN_DIR = r"D:\Qt\workspace\War3Server\run\var\users"
DEFAULT_BACKUP_DIR = r"C:\War3Build\b1-test-backup"
BAD_PASSHASH1 = "0" * 40
BAD_VERIFIER = "0" * 64


def detect_plain_users_dir(conf_path: str) -> str:
    if os.path.isfile(conf_path):
        with open(conf_path, "r", encoding="utf-8", errors="ignore") as f:
            for line in f:
                s = line.strip()
                if s.startswith("storage_path") and "file:mode=plain" in s:
                    m = re.search(r"dir=([^;\"]+)", s)
                    if m:
                        return os.path.normpath(m.group(1))
    return DEFAULT_PLAIN_DIR


def backup_path_for(backup_dir: str, account: str, ext: str) -> Path:
    Path(backup_dir).mkdir(parents=True, exist_ok=True)
    return Path(backup_dir) / f"{account.lower()}.{ext}"


def plain_corrupt(account: str, users_dir: str, backup_dir: str) -> int:
    user_file = Path(users_dir) / account.lower()
    if not user_file.is_file():
        print(f"ERROR: Account file not found: {user_file}", file=sys.stderr)
        return 1

    bak_file = backup_path_for(backup_dir, account, "plain.bak")
    if bak_file.exists():
        print(f"ERROR: Backup already exists ({bak_file}); restore first before corrupting again.", file=sys.stderr)
        return 1

    shutil.copy2(user_file, bak_file)
    content = user_file.read_text(encoding="utf-8", errors="ignore")

    new_content, n_ver = re.subn(
        r'^("BNET\\\\acct\\\\verifier"=").*(")$',
        rf"\g<1>{BAD_VERIFIER}\g<2>",
        content,
        flags=re.MULTILINE,
    )
    new_content, n_hash = re.subn(
        r'^("BNET\\\\acct\\\\passhash1"=").*(")$',
        rf"\g<1>{BAD_PASSHASH1}\g<2>",
        new_content,
        flags=re.MULTILINE,
    )
    if n_ver == 0 and n_hash == 0:
        bak_file.unlink(missing_ok=True)
        print("ERROR: Neither BNET\\\\acct\\\\verifier nor BNET\\\\acct\\\\passhash1 found in user file.", file=sys.stderr)
        return 1

    user_file.write_text(new_content, encoding="utf-8")
    print(f"OK: Backed up account '{account}' to {bak_file}")
    print(f"OK: Corrupted credentials in {user_file} (verifier={n_ver}, passhash1={n_hash}).")
    return 0


def plain_restore(account: str, users_dir: str, backup_dir: str) -> int:
    user_file = Path(users_dir) / account.lower()
    bak_file = backup_path_for(backup_dir, account, "plain.bak")
    if not bak_file.is_file():
        print(f"ERROR: Backup file not found: {bak_file}", file=sys.stderr)
        return 1

    shutil.copy2(bak_file, user_file)
    bak_file.unlink()
    print(f"OK: Restored account '{account}' from backup to {user_file} and removed backup.")
    return 0


def sqlite_corrupt(account: str, db_path: str, table: str, backup_dir: str) -> int:
    if not os.path.isfile(db_path) or os.path.getsize(db_path) == 0:
        print(f"ERROR: SQLite DB missing or empty (0 bytes): {db_path}", file=sys.stderr)
        return 1

    bak_file = backup_path_for(backup_dir, account, "sqlite.bak.json")
    if bak_file.exists():
        print(f"ERROR: Backup already exists ({bak_file}); restore first before corrupting again.", file=sys.stderr)
        return 1

    conn = sqlite3.connect(db_path)
    try:
        cur = conn.cursor()
        cols = [c[1] for c in cur.execute(f"PRAGMA table_info('{table}')").fetchall()]
        if not cols:
            print(f"ERROR: Table '{table}' not found in {db_path}", file=sys.stderr)
            return 1

        target_cols = [c for c in ("acct_verifier", "acct_passhash1") if c in cols]
        if not target_cols:
            print(f"ERROR: No password columns found in {table}: {cols}", file=sys.stderr)
            return 1

        select_sql = f"SELECT {', '.join(target_cols)} FROM {table} WHERE lower(username)=lower(?)"
        row = cur.execute(select_sql, (account,)).fetchone()
        if not row:
            print(f"ERROR: Account '{account}' not found in {table}", file=sys.stderr)
            return 1

        bak_payload = {
            "db_path": db_path,
            "table": table,
            "account": account.lower(),
            "values": dict(zip(target_cols, row)),
        }
        bak_file.write_text(json.dumps(bak_payload, indent=2), encoding="utf-8")

        updates = []
        params = []
        for col in target_cols:
            updates.append(f"{col}=?")
            params.append(BAD_VERIFIER if "verifier" in col else BAD_PASSHASH1)
        params.append(account)
        cur.execute(f"UPDATE {table} SET {', '.join(updates)} WHERE lower(username)=lower(?)", params)
        conn.commit()
        print(f"OK: Backed up account '{account}' to {bak_file}")
        print(f"OK: Corrupted columns {target_cols} in {table} ({db_path}).")
        return 0
    finally:
        conn.close()


def sqlite_restore(account: str, backup_dir: str) -> int:
    bak_file = backup_path_for(backup_dir, account, "sqlite.bak.json")
    if not bak_file.is_file():
        print(f"ERROR: Backup file not found: {bak_file}", file=sys.stderr)
        return 1

    payload = json.loads(bak_file.read_text(encoding="utf-8"))
    db_path = payload["db_path"]
    table = payload["table"]
    values = payload["values"]

    conn = sqlite3.connect(db_path)
    try:
        cur = conn.cursor()
        updates = [f"{col}=?" for col in values.keys()]
        params = list(values.values()) + [payload["account"]]
        cur.execute(f"UPDATE {table} SET {', '.join(updates)} WHERE lower(username)=lower(?)", params)
        conn.commit()
    finally:
        conn.close()

    bak_file.unlink()
    print(f"OK: Restored account '{account}' in {table} ({db_path}) and removed backup.")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Corrupt/restore a local bnetd test Bot account password.")
    parser.add_argument("action", choices=["corrupt", "restore"], help="Operation to perform")
    parser.add_argument("account", help="Bot account username (e.g. testbot01)")
    parser.add_argument("--users-dir", default=None, help="Plain-file users directory (auto-detected from bnetd.conf)")
    parser.add_argument("--sqlite", default=None, help="Use SQLite DB path instead of plain-file backend")
    parser.add_argument("--table", default="pvpgn_BNET", help="SQLite table name (default: pvpgn_BNET)")
    parser.add_argument("--backup-dir", default=DEFAULT_BACKUP_DIR, help=f"Backup directory (default: {DEFAULT_BACKUP_DIR})")
    args = parser.parse_args()

    if args.sqlite:
        if args.action == "corrupt":
            return sqlite_corrupt(args.account, args.sqlite, args.table, args.backup_dir)
        return sqlite_restore(args.account, args.backup_dir)

    users_dir = args.users_dir or detect_plain_users_dir(DEFAULT_BNETD_CONF)
    if args.action == "corrupt":
        return plain_corrupt(args.account, users_dir, args.backup_dir)
    return plain_restore(args.account, users_dir, args.backup_dir)


if __name__ == "__main__":
    sys.exit(main())
