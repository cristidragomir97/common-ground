"""Generate Python types from the same DSDL as the portable C codecs."""
from pathlib import Path
import pycyphal.dsdl

root = Path(__file__).resolve().parents[1]
pycyphal.dsdl.compile(root / "dsdl/commonground", output_directory=root / "build/python")
