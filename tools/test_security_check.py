"""Publication guard tests use only disposable Git repositories and fake secrets."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCANNER = Path(__file__).with_name('security_check.py')
LEGACY = 'legacy/backups/2026-11-05-mega2560/'


class SecurityCheckTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.git('init', '-q')

    def git(self, *args):
        return subprocess.run(['git', '-C', str(self.root), *args], check=True,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE)

    def track(self, name, content=b'public fixture\n'):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content)
        self.git('add', '-f', '--', name)

    def scan(self, *args):
        return subprocess.run([sys.executable, str(SCANNER), '--root', str(self.root), *args],
                              capture_output=True, text=True)

    def test_rejects_private_paths_and_custom_release_outputs(self):
        forbidden = ['.env', 'nested/.env.production', '.device-local/cert.pem',
                     'release/private/provisioning_secret.h', 'release/output.elf',
                     'release/output.bin', 'release/sdkconfig', 'release/sdkconfig.hardware.old',
                     'custom/build-special/config/sdkconfig.h', 'release/client.key',
                     'release/CMakeCache.txt', 'release/CMakeFiles/rules.ninja',
                     'release/libmain.a', 'release/main.o', 'release/firmware.map']
        for name in forbidden:
            self.track(name)
        result = self.scan()
        self.assertEqual(result.returncode, 1)
        for name in forbidden:
            self.assertIn(name, result.stdout)

    def test_allows_only_exact_legacy_binary_paths_and_public_fixtures(self):
        for name in ['.env.example', 'firmware/sdkconfig.defaults',
                     'firmware/wokwi/sdkconfig.defaults', 'fixtures/public-config.json',
                     LEGACY + 'original-eeprom.bin', LEGACY + 'original-flash.bin']:
            self.track(name)
        self.assertEqual(self.scan().returncode, 0)
        self.track(LEGACY + 'new-private-firmware.bin')
        self.assertEqual(self.scan().returncode, 1)

    def test_rejects_private_key_content_without_printing_it(self):
        secret = b'-----BEGIN ' + b'EC PRIVATE KEY-----\nfixture-sensitive-data'
        self.track('fixtures/innocent.txt', secret)
        result = self.scan()
        self.assertEqual(result.returncode, 1)
        self.assertIn('fixtures/innocent.txt', result.stdout)
        self.assertNotIn('fixture-sensitive-data', result.stdout + result.stderr)

    def test_public_certificate_is_allowed(self):
        self.track('fixtures/public.pem', b'-----BEGIN CERTIFICATE-----\npublic')
        self.assertEqual(self.scan().returncode, 0)

    def test_staged_scans_index_even_if_worktree_is_sanitized(self):
        self.track('notes.txt', b'-----BEGIN ' + b'PRIVATE KEY-----\nprivate')
        (self.root / 'notes.txt').write_text('sanitized\n')
        self.assertEqual(self.scan().returncode, 0)
        self.assertEqual(self.scan('--staged').returncode, 1)

    def test_untracked_files_are_not_read_and_local_secret_check_is_opt_in(self):
        secret = 'DisposableFixturePassword123'
        (self.root / '.env').write_text('BETLEM_SETUP_PASSWORD=' + secret + '\n')
        self.track('public.txt', secret.encode())
        self.assertEqual(self.scan().returncode, 0)
        result = self.scan('--check-local-secret')
        self.assertEqual(result.returncode, 1)
        self.assertIn('public.txt', result.stdout)
        self.assertNotIn(secret, result.stdout + result.stderr)

    def test_missing_local_secret_fails_closed_without_traceback(self):
        self.track('public.txt')
        result = self.scan('--check-local-secret')
        self.assertEqual(result.returncode, 2)
        self.assertNotIn('Traceback', result.stdout + result.stderr)


if __name__ == '__main__':
    unittest.main()
