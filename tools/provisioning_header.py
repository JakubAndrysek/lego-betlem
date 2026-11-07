#!/usr/bin/env python3
"""Generate a private build header from .env; never print the secret."""
import argparse
import json
from pathlib import Path


def load_password(path):
    values = []
    for line in Path(path).read_text(encoding='utf-8').splitlines():
        line = line.strip()
        if not line or line.startswith('#'):
            continue
        key, sep, value = line.partition('=')
        if sep and key.strip() == 'BETLEM_SETUP_PASSWORD':
            value = value.strip()
            if value.startswith('"'):
                value = json.loads(value)
            elif value.startswith("'"):
                if len(value) < 2 or not value.endswith("'"):
                    raise ValueError()
                value = value[1:-1]
            values.append(value)
    if len(values) != 1:
        raise ValueError()
    password = values[0]
    if not isinstance(password, str) or not 12 <= len(password) <= 63:
        raise ValueError()
    if any(ord(c) < 32 or ord(c) > 126 for c in password):
        raise ValueError()
    return password


def generate(env_file, output):
    password = load_password(env_file)
    path = Path(output)
    path.parent.mkdir(parents=True, exist_ok=True)
    content = '#pragma once\n#define BETLEM_SETUP_PASSWORD ' + json.dumps(password) + '\n'
    if not path.exists() or path.read_text() != content:
        path.write_text(content)
    path.chmod(0o600)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--env', required=True)
    parser.add_argument('--output', required=True)
    args = parser.parse_args()
    try:
        generate(args.env, args.output)
    except (OSError, ValueError, TypeError):
        parser.exit(1, 'Missing/invalid local .env: set one BETLEM_SETUP_PASSWORD (12–63 printable ASCII characters). Secret values are never logged.\n')
