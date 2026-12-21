"""Optional native implementation of the same two passes as the NumPy query."""
import ctypes as ct
import numpy as np


class NativeQuery:
    def __init__(self, library, data):
        self.lib = ct.CDLL(str(library))
        self.query = self.lib.partition_query
        ptr = ct.c_void_p
        self.query.argtypes = [ct.c_int, ptr, ptr, ct.c_int, ptr, ptr, ptr, ct.c_int, ptr,
                               ptr, ptr, ptr, ct.c_double, ct.c_double, ct.c_double, ptr, ptr]
        self.query.restype = ct.c_int
        self.data = data
        rows, areas = len(data['center']), len(data['area_center'])
        sizes = {'center': (rows, 3), 'radius': (rows,), 'area': (rows,),
                 'area_center': (areas, 3), 'area_radius': (areas,)}
        planes = data['planes']
        if planes.ndim != 4 or planes.shape[0] != rows or planes.shape[2:] != (4,4):
            raise ValueError('invalid directional planes')
        sizes['planes'] = planes.shape
        for key, shape in sizes.items():
            arr = data[key]
            if arr.shape != shape or arr.dtype != (np.int64 if key == 'area' else np.float64):
                raise ValueError(f'invalid {key} table')
            data[key] = np.ascontiguousarray(arr)
        if np.any(data['area'] < 0) or np.any(data['area'] >= areas):
            raise ValueError('invalid area reference')

    def select(self, eye, direction, distance, angle, near_clip, site):
        d = self.data
        count = len(d['center'])
        active = np.empty(len(d['area_center']), dtype=np.uint8)
        selected = np.empty(count, dtype=np.int64)
        mask = None if site is None else np.ascontiguousarray(site, dtype=np.uint8)
        if mask is not None and mask.shape != (count,):
            raise ValueError('invalid visibility mask')
        eye = np.ascontiguousarray(eye, dtype=np.float64)
        direction = np.ascontiguousarray(direction, dtype=np.float64)
        n = self.query(len(active), d['area_center'].ctypes.data, d['area_radius'].ctypes.data,
                       count, d['area'].ctypes.data, d['center'].ctypes.data, d['radius'].ctypes.data,
                       d['planes'].shape[1], d['planes'].ctypes.data, mask.ctypes.data if mask is not None else None,
                       eye.ctypes.data, direction.ctypes.data, distance, angle, near_clip,
                       active.ctypes.data, selected.ctypes.data)
        return selected[:n]
