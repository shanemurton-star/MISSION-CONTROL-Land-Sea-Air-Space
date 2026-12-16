"""No network or production DB access: exercise position receipt freshness."""
import importlib.util
from pathlib import Path
import sys
import unittest
from unittest.mock import patch
ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('maritime_live_gateway', ROOT/'backend/maritime_server.py')
gateway = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = gateway
spec.loader.exec_module(gateway)

class Freshness(unittest.TestCase):
    def event(self, kind='PositionReport', valid=True):
        return {'MetaData':{'MMSI':100000001,'Latitude':47.5,'Longitude':-88.3},
                'MessageType':kind,'Message':{kind:{'Valid':valid,'Sog':10,'Cog':45}}}
    def test_static_and_invalid_messages_do_not_refresh_position(self):
        s=gateway.VesselStore()
        with patch.object(gateway,'record_history'), patch.object(gateway.time,'time',return_value=10000):
            s.ingest(self.event())
        with patch.object(gateway,'record_history'), patch.object(gateway.time,'time',return_value=10100):
            s.ingest(self.event('ShipStaticData'))
            s.ingest(self.event(valid=False))
        self.assertEqual(s._vessels[100000001].position_received_at_utc,10000)
    def test_static_only_not_fresh(self):
        s=gateway.VesselStore()
        with patch.object(gateway.time,'time',return_value=10000):s.ingest(self.event('ShipStaticData'))
        self.assertEqual(s._vessels[100000001].position_received_at_utc,0)
    def test_snapshot_prunes_when_stream_stops(self):
        s=gateway.VesselStore()
        with patch.object(gateway,'record_history'), patch.object(gateway.time,'time',return_value=10000):s.ingest(self.event())
        with patch.object(gateway.time,'time',return_value=12000), patch.object(gateway,'passage_board',return_value=[]), patch.object(gateway,'passage_count_24h',return_value=0), patch.object(gateway,'database_metrics',return_value={}):
            self.assertEqual(s.snapshot('great-lakes')['vessels'],[])

if __name__=='__main__':unittest.main()
