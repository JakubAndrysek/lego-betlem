#!/usr/bin/env python3
"""Reject private provisioning material and build outputs before publication.

Default: inspect current contents of Git-tracked files (including staged additions).
--staged: inspect the complete Git index instead, suitable for pre-commit checks.
Only --check-local-secret reads local .env; output never includes file contents.
This is a focused publication guard, not a general-purpose credential detector.
"""
import argparse
import os
from pathlib import Path, PurePosixPath
import re
import subprocess
import sys

# These are intentional historical AVR backups, not ESP firmware artifacts.
LEGACY_BINARIES = frozenset({
    'legacy/backups/2026-11-05-mega2560/original-eeprom.bin',
    'legacy/backups/2026-11-05-mega2560/original-flash.bin',
})
PRIVATE_KEY = re.compile(rb'-----BEGIN (?:[A-Z0-9]+ )*PRIVATE KEY-----')


def forbidden_path(name):
    path = PurePosixPath(name)
    base = path.name.lower()
    parts = [part.lower() for part in path.parts]
    if base == '.env' or (base.startswith('.env.') and base != '.env.example'):
        return True
    if any(part in {'.device-local', 'private-tls', 'tls-private', 'private_tls'}
           or part in {'build', 'cmakefiles'} or part.startswith('build-') for part in parts):
        return True
    if base in {'provisioning_secret.h', 'tls_private_key.h', 'tls_credentials.h',
                'web_tls_key.pem', 'web_tls_cert.pem', 'cmakecache.txt', 'build.ninja',
                'compile_commands.json', 'flasher_args.json', 'flash_args'}:
        return True
    if base.startswith('sdkconfig') and not base.endswith('.defaults'):
        return True
    if path.suffix.lower() in {'.elf', '.bin', '.uf2', '.key', '.p12', '.pfx', '.o', '.a', '.map'}:
        return name not in LEGACY_BINARIES
    return False


def git(root, *args):
    return subprocess.run(['git', '-C', str(root), *args], check=True,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE).stdout


def scan(root, staged=False, secret=None):
    paths = git(root, 'ls-files', '-z', '--cached').split(b'\0')
    violations = set()
    for raw in paths:
        if not raw:
            continue
        name = os.fsdecode(raw)
        if forbidden_path(name):
            violations.add(name)
            continue
        path = root / name
        if staged:
            content = git(root, 'show', ':' + name)
        elif path.is_symlink():
            # Publishing a symlink does not publish the target's local contents.
            content = os.fsencode(os.readlink(path))
        elif not path.exists():
            # An unstaged deletion may still publish its index contents.
            content = git(root, 'show', ':' + name)
        else:
            content = path.read_bytes()
        if PRIVATE_KEY.search(content) or (secret and secret in content):
            violations.add(name)
    return sorted(violations)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--staged', action='store_true')
    parser.add_argument('--check-local-secret', action='store_true',
                        help='explicitly read local .env and reject its setup password in tracked content')
    args = parser.parse_args()
    try:
        root = Path(os.fsdecode(git(args.root, 'rev-parse', '--show-toplevel')).strip())
        secret = None
        if args.check_local_secret:
            from provisioning_header import load_password
            secret = load_password(root / '.env').encode('utf-8')
        violations = scan(root, args.staged, secret)
    except (OSError, ValueError, TypeError, subprocess.CalledProcessError):
        print('Publication check could not complete; verify Git state and requested local configuration.', file=sys.stderr)
        return 2
    if violations:
        print('Publication check rejected these paths:')
        for name in violations:
            # repr escapes control characters in hostile/unusual Git filenames.
            print('  ' + repr(name))
        return 1
    print('Publication check passed for Git-tracked content.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
