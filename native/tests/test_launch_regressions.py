#!/usr/bin/env python3
"""Launcher and installer regressions, exercised with a fake Cog on the host."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
APP = ROOT / 'source_r36h/Fire4Nix'


class LaunchTests(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        self.app = self.tmp / 'Fire4Nix'
        shutil.copytree(APP, self.app)
        fake = self.tmp / 'fake'
        fake.mkdir()
        (fake / 'cog').write_text('#!/bin/sh\nprintf "%s\\n" "$@" > "$FAKE_COG_ARGS"\n')
        (fake / 'cog').chmod(0o755)
        self.args = self.tmp / 'cog-args'
        self.env = {
            'PATH': f"{fake}:{os.environ['PATH']}",
            'HOME': str(self.tmp / 'home'),
            'XDG_RUNTIME_DIR': str(self.tmp),
            'FAKE_COG_ARGS': str(self.args),
            'FIRE4NIX_ENGINE': 'cog',
        }

    def pages(self, *command):
        result = subprocess.run(['bash', *map(str, command)], env=self.env, text=True,
                                capture_output=True, timeout=60)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return [a for a in self.args.read_text().splitlines() if not a.startswith('--')]

    def test_run_browser_opens_only_the_requested_page(self):
        self.assertEqual(self.pages(self.app / 'scripts/run_browser.sh', 'https://a.test/'),
                         ['https://a.test/'])

    def test_run_browser_defaults_to_offline_home(self):
        self.assertEqual(self.pages(self.app / 'scripts/run_browser.sh'),
                         [f'file://{self.app}/www/inicio.html'])

    def test_cog_script_reaches_the_engine(self):
        self.assertEqual(self.pages(self.app / 'scripts/wpe_cog_launch.sh', 'https://a.test/'),
                         ['https://a.test/'])

    def test_generated_launcher_starts(self):
        installer = (self.app / 'Install-Fire4Nix.sh').read_text()
        body = installer.split("cat > \"$LAUNCHER_PATH\" <<'EOF'\n", 1)[1].split('\nEOF\n', 1)[0]
        launcher = self.app / 'Fire4Nix Browser.f4a'
        launcher.write_text(body + '\n')
        (self.app / 'scripts/run_browser.sh').chmod(0o755)
        self.assertEqual(self.pages(launcher, 'https://a.test/'), ['https://a.test/'])

    def test_first_library_path_has_no_empty_entry(self):
        script = ('source "$1"; unset P; fire4nix_prepend_path_unique P /a; printf "%s\\n" "$P";'
                  'fire4nix_prepend_path_unique P /b; fire4nix_prepend_path_unique P /a; printf "%s\\n" "$P"')
        out = subprocess.run(['bash', '-c', script, '_', str(APP / 'scripts/fire4nix_env.sh')],
                             env=self.env, text=True, capture_output=True, check=True).stdout
        self.assertEqual(out.split(), ['/a', '/b:/a'])

    def test_emulationstation_entry_is_added_once_and_removed(self):
        cfg = self.tmp / 'es_systems.cfg'
        cfg.write_text('<systemList>\n  <system>\n    <name>nes</name>\n  </system>\n</systemList>\n')
        tool = ['python3', str(self.app / 'install-es-system.py'), '--cfg-file', str(cfg)]
        names = lambda: [e.text for e in ET.parse(cfg).iter('name')]
        for _ in range(2):
            subprocess.run(tool + ['--install-dir', str(self.app)], check=True, capture_output=True)
            self.assertEqual(names(), ['nes', 'fire4nix'])
        subprocess.run(tool + ['--remove'], check=True, capture_output=True)
        self.assertEqual(names(), ['nes'])


if __name__ == '__main__':
    unittest.main()
