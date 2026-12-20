"""Bundle the existing Linux build and generated PyCyphal types in a wheel."""
from pathlib import Path
from shutil import copy2, copytree, ignore_patterns

from setuptools import Distribution, setup
from setuptools.command.build_py import build_py

root = Path(__file__).resolve().parents[1]


class NativeDistribution(Distribution):
    def has_ext_modules(self):
        # The ctypes library makes the wheel platform-specific.
        return True


class DesktopBuild(build_py):
    def run(self):
        generated = root / "build/python"
        output = Path(self.build_lib)
        for namespace in ("bento", "uavcan"):
            copytree(generated / namespace, output / namespace, dirs_exist_ok=True,
                     ignore=ignore_patterns("__pycache__"))
        copy2(generated / "nunavut_support.py", output)
        # Replace the generated namespace initializer with the public SDK.
        super().run()
        copy2(root / "python/bento/__init__.py", output / "bento")
        copy2(root / "build/libbento_desktop.so", output / "bento")
        copy2(root / "protocol/example-ports.json", output / "bento")
        for dep in ("libcanard", "o1heap"):
            copy2(root / "core/third_party" / dep / "LICENSE", output / "bento" / f"LICENSE-{dep}")
        copy2(root / "build/python/LICENSE-uavcan", output / "uavcan")


setup(distclass=NativeDistribution, cmdclass={"build_py": DesktopBuild})
