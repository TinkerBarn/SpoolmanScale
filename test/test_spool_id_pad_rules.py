"""Verify that the shared spool picker keeps only an explicitly allowed tag."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).parents[1]
source = r"""
#include "ui/spool_id_pad_rules.h"
#include <cassert>

int main() {
  const char* original = "AA:BB:CC:DD";
  const char* replacement = "AA:BB:CC:DE";
  assert(spoolIdPadAcceptsReader(false, "", nullptr));
  assert(!spoolIdPadAcceptsReader(true, original, nullptr));
  assert(!spoolIdPadAcceptsReader(true, original, ""));
  assert(spoolIdPadAcceptsReader(true, original, original));
  assert(!spoolIdPadAcceptsReader(true, replacement, original));
  assert(!spoolIdPadAcceptsReader(true, "", original));
}
"""

with tempfile.TemporaryDirectory() as tmp:
    cpp = Path(tmp) / "test.cpp"
    binary = Path(tmp) / "test"
    cpp.write_text(source, encoding="utf-8")
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-I", str(root / "src"), str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print("spool ID pad reader rules: ok")
