"""Make gathers application sources without including nested build outputs."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class SourceDiscoveryTests(unittest.TestCase):
    def test_build_outputs_are_excluded_and_nested_sources_are_preserved(self):
        with tempfile.TemporaryDirectory(prefix='orion-sources-') as directory:
            root = Path(directory)
            app = root / 'apps/groove'
            sources = ['controller.c', 'datasource/library.c', 'dialogs/export.c']
            excluded = ['components/card.c', 'tests/test.c', 'reel/render.c']
            generated = ['Build/Intermediates.noindex/DerivedSources/u_groove.c',
                         'build/generated/u_groove.c', 'DerivedData/Sources/u_groove.c',
                         'nested/Build/DerivedSources/u_groove.c']
            for name in ['main.c', 'groove.h', 'components/card.h', *sources, *excluded, *generated]:
                path = app / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            for name in generated:
                (app / name).with_suffix('.h').touch()

            expected = [app / name for name in sorted(sources)]
            makefile = root / 'scan.mk'
            makefile.write_text('include tools/app_sources.mk\n'
                                'sources:\n\t@$(call app_unity_sources,"$(APP_DIR)")\n'
                                "headers:\n\t@$(call find_app_sources,\"$(APP_DIR)\",-name '*.h')\n")
            env = {k: v for k, v in os.environ.items() if k not in ('MAKEFLAGS', 'MFLAGS', 'MAKELEVEL')}
            for target, paths in [('sources', expected),
                                  ('headers', [app / 'groove.h', app / 'components/card.h'])]:
                with self.subTest(target=target):
                    output = subprocess.check_output(['make', '-s', '-f', str(makefile),
                                                      f'APP_DIR={app}', target], cwd=ROOT, env=env, text=True)
                    self.assertEqual(sorted(output.splitlines()), sorted(str(p) for p in paths))


if __name__ == '__main__':
    unittest.main()
