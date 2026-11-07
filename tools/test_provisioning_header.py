import importlib.util
from pathlib import Path
import tempfile
import unittest
spec = importlib.util.spec_from_file_location('provisioning_header', Path(__file__).with_name('provisioning_header.py'))
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

class ProvisioningTest(unittest.TestCase):
    def test_generate_quotes_without_executing_shell(self):
        with tempfile.TemporaryDirectory() as tmp:
            env = Path(tmp) / '.env'
            env.write_text('BETLEM_SETUP_PASSWORD=\'Public$(no-execution)"123\'\n')
            out = Path(tmp) / 'generated.h'
            module.generate(env, out)
            self.assertIn(r'Public$(no-execution)\"123', out.read_text())
            self.assertEqual(out.stat().st_mode & 0o777, 0o600)

    def test_reject_missing_duplicate_short_long_and_control_values(self):
        for value in ['', 'OTHER=public', 'BETLEM_SETUP_PASSWORD=short',
                      'BETLEM_SETUP_PASSWORD=' + 'x'*64,
                      'BETLEM_SETUP_PASSWORD="publictest\\n123"',
                      'BETLEM_SETUP_PASSWORD=publictest123\nBETLEM_SETUP_PASSWORD=publictest456']:
            with self.subTest(value=value), tempfile.TemporaryDirectory() as tmp:
                path = Path(tmp) / '.env'
                path.write_text(value)
                with self.assertRaises((ValueError, TypeError)):
                    module.load_password(path)

if __name__ == '__main__':
    unittest.main()
