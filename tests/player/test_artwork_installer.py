"""Check full-MCU restoration for success, write failure and interrupted installation."""
import contextlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts'))
from install_station_art import temporary_installer


class RestorationTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.backup = Path(self.directory.name) / 'original-full-mcu.bin'
        self.backup.write_bytes(b'\xff' * 262144)
        self.installer = Path(self.directory.name) / 'temporary-installer.bin'
        self.program = Mock()
        output = contextlib.redirect_stdout(io.StringIO())
        output.__enter__()
        self.addCleanup(output.__exit__, None, None, None)

    def assert_restored(self):
        self.assertEqual(self.program.call_args_list,
                         [unittest.mock.call(self.installer), unittest.mock.call(self.backup)])

    def test_success_restores_original_full_image(self):
        with temporary_installer(self.program, self.installer, self.backup):
            self.program.assert_called_once_with(self.installer)
        self.assert_restored()

    def test_partial_installer_programming_failure_restores_backup(self):
        self.program.side_effect = [RuntimeError('programming failed'), None]
        with self.assertRaisesRegex(RuntimeError, 'programming failed'):
            with temporary_installer(self.program, self.installer, self.backup):
                self.fail('Installer must not run after failed programming')
        self.assert_restored()

    def test_artwork_verification_failure_restores_backup(self):
        with self.assertRaisesRegex(ValueError, 'readback mismatch'):
            with temporary_installer(self.program, self.installer, self.backup):
                raise ValueError('readback mismatch')
        self.assert_restored()

    def test_keyboard_interrupt_restores_backup(self):
        with self.assertRaises(KeyboardInterrupt):
            with temporary_installer(self.program, self.installer, self.backup):
                raise KeyboardInterrupt()
        self.assert_restored()

    def test_incomplete_backup_prevents_programming(self):
        self.backup.write_bytes(b'\xff' * 65536)
        with self.assertRaisesRegex(ValueError, 'Incomplete MCU backup'):
            with temporary_installer(self.program, self.installer, self.backup):
                self.fail('Incomplete backup accepted')
        self.program.assert_not_called()

    def test_restore_failure_is_reported(self):
        self.program.side_effect = [None, RuntimeError('restore failed')]
        with self.assertRaisesRegex(RuntimeError, 'restore failed'):
            with temporary_installer(self.program, self.installer, self.backup):
                pass
        self.assert_restored()


if __name__ == '__main__':
    unittest.main()
