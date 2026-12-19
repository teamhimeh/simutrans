"""Regression tests for layered train meshes. No game or local pakset needed."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from asset_model import _Model, model_class
from vehicle_doors import sliding_faces
import road_assets
import rail_assets as rail


def model(far=False):
    m = _Model()
    m.far = far
    return m


def faces(m, rgb, axis):
    """Coordinates of planes normal to the given axis, in model metres."""
    target = tuple(v / 255 for v in bytes.fromhex(rgb))
    for points, color, *_ in m.faces:
        if color == target and all(p[axis] == points[0][axis] for p in points):
            yield points[0][axis], points


class TrainSurfaces(unittest.TestCase):
    def test_collector_insulators_end_inside_frame(self):
        for raised in (False, True):
            m = model()
            rail.collector(m, 0, 4, raised)
            # The collector shoe is made of the same metal but much narrower.
            plate = [(h, points) for h, points in faces(m, rail.FRAME, 1)
                     if max(p[2] for p in points) - min(p[2] for p in points) > 1]
            top, frame = max(plate)
            bottom = min(plate)[0]
            caps = [points for h, points in faces(m, 'AB957A', 1) if h > bottom]
            self.assertTrue(caps)
            for cap in caps:
                for p in cap:
                    self.assertLess(p[1], top - .01)
                    for i in (0, 2):
                        self.assertLess(abs(p[i]), max(abs(q[i]) for q in frame))


class SlidingDoors(unittest.TestCase):
    def test_continuous_stripe(self):
        m = model()
        m.passenger_door(-1,0,1,1,3,1.1)
        for x in (-1.2,-1):
            m.poly([(x,1.4,-2),(x,1.4,2),(x,1.6,2),(x,1.6,-2)],'FFF000')
        result = list(sliding_faces(m.faces,m.doors))
        slide = [f for f in result if f[4].startswith('s3d-slide')]
        self.assertEqual(len(slide),2)
        for pts,_,_,normals,tag in slide:
            _,travel,stop = tag.split()
            self.assertEqual(float(travel),float(stop))
            self.assertEqual(len(normals),4)
            self.assertEqual({p[2] for p in pts},{0,float(stop)})
            self.assertTrue(all(p[0]==-1.2 for p in pts))
        fixed = [f[0] for f in result if not f[4]]
        self.assertEqual(len(fixed),3)
        for pts in fixed:
            if pts[0][0]==-1.2:
                self.assertTrue(all(p[2]<=-.5 for p in pts) or all(p[2]>=.5 for p in pts))

    def test_half_turn_and_single_leaf(self):
        m = model()
        m.passenger_door(-1,2,1,1,3,1.1,single=True)
        m.transform_doors(m,.1,-1)
        d, = m.doors
        self.assertEqual((d.side,d.z,d.width),(1,-.2,.1))
        m.poly([(.12,.15,-.24),(.12,.15,-.16),(.12,.25,-.16),(.12,.25,-.24)],'FFCC00')
        leaf,entry = sliding_faces(m.faces,m.doors)
        self.assertEqual(leaf[4],'s3d-slide 0.1000000 -0.1500000')
        self.assertTrue(entry[4].startswith('s3d-entry'))

    def test_left_bus_doors_and_closed_lod(self):
        with TemporaryDirectory() as tmp:
            road_assets.generate(model_class(tmp),sliding_only={'bus'})
            near = (Path(tmp)/'bus.obj').read_text()
            self.assertEqual(near.count('g s3d-entry'),2)
            self.assertEqual(near.count('g s3d-slide'),4)
            self.assertNotIn('s3d-',(Path(tmp)/'lod/bus.obj').read_text())


if __name__ == '__main__':
    unittest.main()
