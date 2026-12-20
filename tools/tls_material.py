#!/usr/bin/env python3
"""Create a local device CA and TLS credentials; never log key material."""
import argparse
import ipaddress
import json
import os
from pathlib import Path
import re
import subprocess


def run(*args):
    return subprocess.run(['openssl', *args], check=True, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE).stdout


def hosts_from_env(path):
    hosts = '192.168.4.1,betlem.local'
    for line in Path(path).read_text().splitlines():
        key, sep, value = line.strip().partition('=')
        if sep and key.strip() == 'BETLEM_TLS_HOSTS':
            hosts = value.strip()
    return hosts


def subject_names(hosts):
    names = []
    for host in hosts.split(','):
        host = host.strip()
        try:
            names.append('IP:' + str(ipaddress.ip_address(host)))
        except ValueError:
            if not re.fullmatch(r'(?=.{1,253}$)[A-Za-z0-9](?:[A-Za-z0-9.-]*[A-Za-z0-9])?', host):
                raise ValueError('Invalid TLS hostname')
            if any(not label or len(label) > 63 or label.startswith('-') or label.endswith('-')
                   for label in host.split('.')):
                raise ValueError('Invalid TLS hostname')
            names.append('DNS:' + host.lower())
    if not names or len(names) > 16:
        raise ValueError('Expected 1–16 TLS hostnames')
    return ','.join(sorted(set(names)))


def generate(directory, output, hosts):
    san = subject_names(hosts)
    directory, output = Path(directory), Path(output)
    old_umask = os.umask(0o077)
    try:
        directory.mkdir(parents=True, exist_ok=True, mode=0o700)
        directory.chmod(0o700)
        ca_key, ca_cert = directory / 'ca-key.pem', directory / 'ca-cert.pem'
        key, cert = directory / 'server-key.pem', directory / 'server-cert.pem'
        manifest = directory / 'hosts.json'
        if ca_key.exists() != ca_cert.exists():
            raise ValueError('Incomplete local CA; restore its matching files')
        if not ca_key.exists():
            run('genpkey', '-algorithm', 'EC', '-pkeyopt', 'ec_paramgen_curve:P-256', '-out', str(ca_key))
            run('req', '-new', '-x509', '-sha256', '-days', '3650', '-key', str(ca_key),
                '-subj', '/CN=Betlem local device CA', '-out', str(ca_cert),
                '-addext', 'basicConstraints=critical,CA:TRUE',
                '-addext', 'subjectKeyIdentifier=hash',
                '-addext', 'keyUsage=critical,keyCertSign,cRLSign')
        regenerate = not (key.exists() and cert.exists() and manifest.exists())
        if not regenerate:
            regenerate = manifest.read_text() != json.dumps(san)
            if not regenerate:
                try:
                    run('x509', '-in', str(cert), '-checkend', str(30 * 86400), '-noout')
                    run('verify', '-x509_strict', '-CAfile', str(ca_cert), str(cert))
                    regenerate = (run('x509', '-in', str(cert), '-pubkey', '-noout') !=
                                  run('pkey', '-in', str(key), '-pubout'))
                except subprocess.CalledProcessError:
                    regenerate = True
        if regenerate:
            csr, extensions = directory / 'server.csr', directory / 'server.ext'
            run('genpkey', '-algorithm', 'EC', '-pkeyopt', 'ec_paramgen_curve:P-256', '-out', str(key))
            run('req', '-new', '-sha256', '-key', str(key), '-subj', '/CN=Betlem', '-out', str(csr))
            extensions.write_text('basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\n'
                                  'subjectKeyIdentifier=hash\nauthorityKeyIdentifier=keyid,issuer\n'
                                  'extendedKeyUsage=serverAuth\nsubjectAltName=' + san + '\n')
            run('x509', '-req', '-sha256', '-days', '825', '-in', str(csr), '-CA', str(ca_cert),
                '-CAkey', str(ca_key), '-CAcreateserial', '-extfile', str(extensions), '-out', str(cert))
            run('verify', '-x509_strict', '-CAfile', str(ca_cert), str(cert))
            manifest.write_text(json.dumps(san))
            csr.unlink()
            extensions.unlink()
        # Only the leaf certificate/key are embedded. The CA private key stays on the PC.
        content = '#pragma once\n'
        for name, path in [('WEB_TLS_CERT', cert), ('WEB_TLS_KEY', key)]:
            content += 'static const char ' + name + '[] = ' + json.dumps(path.read_text()) + ';\n'
        output.parent.mkdir(parents=True, exist_ok=True)
        if not output.exists() or output.read_text() != content:
            output.write_text(content)
        output.chmod(0o600)
        for path in directory.iterdir():
            if path.is_file():
                path.chmod(0o600)
    finally:
        os.umask(old_umask)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--directory', required=True)
    parser.add_argument('--output', required=True)
    parser.add_argument('--env', required=True)
    args = parser.parse_args()
    try:
        generate(args.directory, args.output, hosts_from_env(args.env))
    except (OSError, ValueError, subprocess.CalledProcessError):
        parser.exit(1, 'TLS provisioning failed; check OpenSSL, BETLEM_TLS_HOSTS and local CA files. No key material was logged.\n')
