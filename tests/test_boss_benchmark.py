"""Reject incomplete replay receipts rather than recording misleading results."""
import importlib.util
from pathlib import Path
import tempfile
import unittest

spec=importlib.util.spec_from_file_location('boss_benchmark',Path(__file__).resolve().parents[1]/'tools/fork-boss-benchmark.py')
benchmark=importlib.util.module_from_spec(spec);spec.loader.exec_module(benchmark)
LOG=('arena_ticks=360 frames=1080 paused_frames=0 checksum=92afc53d5767c04c hidden=1 renderer=software\n'
     'arena_boss_health=0 clear_tick=180 damage1=220 damage2=220 hp1=76 hp2=64\n'
     'arena_lifecycle_summary downs=0,0 respawns=0,0 retries=0\n')


class BossBenchmarkTests(unittest.TestCase):
    def test_complete_metrics_and_incomplete_run_rejection(self):
        result=benchmark.metrics(LOG,360)
        self.assertEqual((result['clear_tick'],result['damage_dealt'],result['final_health']),(180,[220,220],[76,64]))
        for text in (LOG.replace('ticks=360','ticks=359'),LOG.replace('hidden=1','hidden=0'),
                     LOG.replace('retries=0','retries=1'),LOG.replace('boss_health=0','boss_health=20'),
                     LOG.replace('clear_tick=180','clear_tick=400'),LOG.split('arena_lifecycle')[0]):
            with self.subTest(text=text),self.assertRaises(ValueError):benchmark.metrics(text,360)

    def test_timeout_is_not_reported_as_a_clear(self):
        result=benchmark.metrics(LOG.replace('boss_health=0','boss_health=120').replace('clear_tick=180','clear_tick=0'),360)
        self.assertIsNone(result['clear_tick']);self.assertFalse(result['cleared'])

    def test_controls_reject_missing_ticks_and_invalid_buttons(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'input'
            header='SFE_COOP_INPUT_V1 ALL_RANGE_BOSS_V1 4133128257\n'
            path.write_text(header+'0 32768 16384\n1 0 0\n')
            self.assertEqual(benchmark.controls(path),[(0,32768,16384),(1,0,0)])
            for body in ('1 0 0\n','0 -1 0\n','0 65536 0\n','0 0\n',''):
                path.write_text(header+body)
                with self.subTest(body=body),self.assertRaises(ValueError):benchmark.controls(path)


if __name__=='__main__':unittest.main()
