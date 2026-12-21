#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
import sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools/ova"))
from author_local_articulated import taunt_manifest
class ManifestTests(unittest.TestCase):
 def test_actual_line_boundaries_and_runtime_clip_ranges(self):
  ranges={name:{'first':first,'count':count} for name,first,count in [('offensive',0,45),('defensive',45,46),('dance',91,160),('mockery',251,45)]}
  text=taunt_manifest(ranges);rows=text.splitlines()
  self.assertEqual(len(rows),5);self.assertEqual(rows[0],'OVA_TAUNT_7')
  self.assertNotIn('\\n',text);self.assertEqual(rows[3].split(),['dance','91','160','25'])
if __name__=='__main__':unittest.main()
