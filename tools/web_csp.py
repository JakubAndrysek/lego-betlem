#!/usr/bin/env python3
"""Hash the exact embedded inline script for Content-Security-Policy."""
import argparse
import base64
import hashlib
import re
from pathlib import Path


def generate(source, output):
    scripts = re.findall(rb'<script>(.*?)</script>', Path(source).read_bytes(), re.S)
    if len(scripts) != 1:
        raise ValueError('Expected exactly one inline script')
    digest = base64.b64encode(hashlib.sha256(scripts[0]).digest()).decode('ascii')
    policy = ("default-src 'self'; script-src 'sha256-" + digest + "'; "
              "style-src 'self' 'unsafe-inline'; connect-src 'self'; "
              "object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'self'")
    path = Path(output)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text('#pragma once\n#define WEB_CSP "' + policy + '"\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', required=True)
    parser.add_argument('--output', required=True)
    args = parser.parse_args()
    generate(args.source, args.output)
