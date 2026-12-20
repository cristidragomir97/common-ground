import json
from pathlib import Path
import re
import unittest

from tools.generate import port_header


class Ports(unittest.TestCase):
    def test_documented_bindings(self):
        table = json.loads(Path("protocol/example-ports.json").read_text())
        port_header(table)
        spec = Path("docs/03-messages.md").read_text()
        rows = re.findall(r"^\| [^|]+ \| (\w+)\.(\w+) \| (\d+) \|$", spec, re.M)
        bindings = {}
        for namespace, name, number in rows:
            key = namespace + "." + re.sub(r"(?<!^)([A-Z])", r"_\1", name).lower()
            bindings[key] = int(number)
        self.assertEqual(bindings, table["subjects"] | table["services"])
        self.assertNotIn(7509, table["subjects"].values())
        self.assertNotIn(430, table["services"].values())

    def test_ranges_and_duplicates(self):
        for group, limit in (("subjects", 6143), ("services", 255)):
            table = {"subjects": {}, "services": {}}
            table[group] = {"a": 0, "b": limit}
            port_header(table)
            for bad in (-1, 0, limit + 1, True, 1.5, "1"):
                with self.subTest(group=group, bad=bad), self.assertRaises(ValueError):
                    table[group]["b"] = bad
                    port_header(table)
