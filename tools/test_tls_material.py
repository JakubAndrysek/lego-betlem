import hashlib
from pathlib import Path
import subprocess
import tempfile
import unittest

from tls_material import generate, subject_names
from web_csp import generate as generate_csp


class TLSMaterialTest(unittest.TestCase):
    def test_names_reject_extension_injection(self):
        for host in ['', 'localhost\nCA:TRUE', '*.example.com', 'bad,,host', '-bad.local', 'bad..local']:
            with self.subTest(host=host), self.assertRaises(ValueError):
                subject_names(host)
        self.assertEqual(subject_names('192.168.4.1,Betlem.local'), 'DNS:betlem.local,IP:192.168.4.1')

    def test_chain_san_permissions_reuse_and_host_change(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tls, header = root / 'tls', root / 'private/tls_credentials.h'
            generate(tls, header, '192.168.4.1,betlem.local')
            ca = (tls / 'ca-cert.pem').read_bytes()
            cert = (tls / 'server-cert.pem').read_bytes()
            key = (tls / 'server-key.pem').read_bytes()
            self.assertEqual(header.stat().st_mode & 0o777, 0o600)
            self.assertEqual(tls.stat().st_mode & 0o777, 0o700)
            content = header.read_text()
            self.assertIn('WEB_TLS_KEY', content)
            # Root CA signing key must never be embedded into device firmware.
            self.assertNotIn((tls / 'ca-key.pem').read_text().splitlines()[1], content)
            subprocess.run(['openssl', 'verify', '-x509_strict', '-CAfile', str(tls / 'ca-cert.pem'),
                            '-verify_ip', '192.168.4.1', str(tls / 'server-cert.pem')],
                           check=True, capture_output=True)
            generate(tls, header, '192.168.4.1,betlem.local')
            self.assertEqual(cert, (tls / 'server-cert.pem').read_bytes())
            self.assertEqual(key, (tls / 'server-key.pem').read_bytes())
            # A partial/failed earlier regeneration must not embed a mismatched key.
            subprocess.run(['openssl', 'genpkey', '-algorithm', 'EC', '-pkeyopt',
                            'ec_paramgen_curve:P-256', '-out', str(tls / 'server-key.pem')],
                           check=True, capture_output=True)
            generate(tls, header, '192.168.4.1,betlem.local')
            self.assertNotEqual(cert, (tls / 'server-cert.pem').read_bytes())
            generate(tls, header, '192.168.4.1,192.168.0.191')
            self.assertEqual(ca, (tls / 'ca-cert.pem').read_bytes())
            self.assertNotEqual(cert, (tls / 'server-cert.pem').read_bytes())
            subprocess.run(['openssl', 'verify', '-x509_strict', '-CAfile', str(tls / 'ca-cert.pem'),
                            '-verify_ip', '192.168.0.191', str(tls / 'server-cert.pem')],
                           check=True, capture_output=True)

    def test_incomplete_ca_fails_closed(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'ca-cert.pem').write_text('not a private key')
            with self.assertRaises(ValueError):
                generate(root, root / 'header.h', '192.168.4.1')

    def test_csp_hashes_exact_inline_bytes(self):
        import base64
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            js = b'\nconsole.log("public fixture");\n'
            (root / 'index.html').write_bytes(b'<script>' + js + b'</script>')
            generate_csp(root / 'index.html', root / 'csp.h')
            self.assertIn(base64.b64encode(hashlib.sha256(js).digest()).decode(),
                          (root / 'csp.h').read_text())


if __name__ == '__main__':
    unittest.main()
