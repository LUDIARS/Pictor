"""Two vectorized passes over a baked static scene. Distances use scene units."""
import argparse
import json
from pathlib import Path

import numpy as np


def intersects(center, radius, eye, direction, distance, angle):
    delta = center - eye
    depth = delta @ direction
    radial = np.linalg.norm(delta - depth[:, None] * direction, axis=1)
    return ((np.linalg.norm(delta, axis=1) <= distance + radius) &
            (depth >= -radius) &
            (radial * np.cos(angle) - depth * np.sin(angle) <= radius))


class VisibilityIndex:
    def __init__(self, path, site=None, native=None):
        with np.load(path, allow_pickle=False) as source:
            self.data = {k: source[k] for k in source.files}
        self.native = None
        if native is not None:
            from native_query import NativeQuery
            self.native = NativeQuery(native, self.data)
        self.site = None
        if site is not None:
            with np.load(site, allow_pickle=False) as baked:
                if (baked['source'] != self.data['source'] or
                        not np.array_equal(baked['ids'], self.data['ids'])):
                    raise ValueError('invalid site index for scene')
                self.site = {k: baked[k] for k in ('eye', 'radius', 'guard', 'keep')}
                self.site['max_distance'] = float(baked['max_distance']) if 'max_distance' in baked else np.inf
                if 'direction' in baked:
                    self.site.update({k: baked[k] for k in ('direction','half_angle','near_clip','visual_range')})
                if 'raster_size' in baked:
                    self.site.update({k: baked[k] for k in ('raster_size','angle_margin')})

    def query(self, eye, direction, distance, angle, angle_margin=np.radians(8),
              distance_margin=32., near_clip=1., raster_size=None):
        """angle is the outer half-angle in radians; distance is radial."""
        eye = np.asarray(eye, dtype=float)
        direction = np.asarray(direction, dtype=float)
        norm = np.linalg.norm(direction)
        if not (eye.shape == (3,) and direction.shape == (3,) and
                np.isfinite(eye).all() and np.isfinite(norm) and norm > 0 and
                np.isfinite(distance) and distance > 0 and 0 < angle < np.pi / 2 and
                np.isfinite(distance_margin) and distance_margin >= 0 and
                np.isfinite(near_clip) and near_clip >= 0 and
                0 <= angle_margin < np.pi / 2 - angle):
            raise ValueError("invalid query")
        direction = direction / norm
        raster_matches = (self.site is None or 'raster_size' not in self.site or
                          (np.array_equal(raster_size, self.site['raster_size'])
                           and angle_margin <= self.site['angle_margin'] + 1e-10))
        shot_matches = (self.site is None or 'direction' not in self.site or
                        (np.allclose(direction, self.site['direction'], rtol=0, atol=1e-10)
                         and abs(near_clip - self.site['near_clip']) < 1e-9
                         and abs(angle - self.site['half_angle']) < 1e-9
                         and abs(distance - self.site['visual_range']) < 1e-7))
        angle += angle_margin
        distance += distance_margin
        d = self.data
        mask = None
        if (self.site is not None and raster_matches and shot_matches
                and np.all(np.abs(eye-self.site['eye']) <= self.site['radius'])
                and near_clip / np.cos(angle) <= self.site['guard'] and distance <= self.site['max_distance']):
            mask = self.site['keep']
        if self.native:
            return self.native.select(eye, direction, distance, angle, near_clip, mask)
        areas = intersects(d['area_center'], d['area_radius'], eye, direction, distance, angle)
        candidates = areas[d['area']]
        if mask is not None:
            candidates &= mask
        rows = np.flatnonzero(candidates)
        hit = intersects(d['center'][rows], d['radius'][rows], eye, direction, distance, angle)
        planes = d['planes'][rows]
        signed = np.einsum('...i,i->...', planes[..., :3], eye) + planes[..., 3]
        signed[..., 0] -= near_clip / np.cos(angle)
        hidden = np.any(np.all(signed > 0.001, axis=-1), axis=-1)
        return rows[hit & ~hidden]

    def residents(self, rows):
        d = self.data
        result = {}
        for row in rows:
            result.setdefault(str(d['owner'][row]), []).append(str(d['ids'][row]))
        return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('index', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--eye', type=float, nargs=3, required=True)
    parser.add_argument('--direction', type=float, nargs=3, required=True)
    parser.add_argument('--distance', type=float, required=True)
    parser.add_argument('--half-angle', type=float, required=True)
    parser.add_argument('--angle-margin', type=float, default=8.)
    parser.add_argument('--distance-margin', type=float, default=32.)
    parser.add_argument('--near-clip', type=float, default=1.)
    parser.add_argument('--site', type=Path)
    parser.add_argument('--native', type=Path)
    parser.add_argument('--size', type=int, nargs=2)
    args = parser.parse_args()
    index = VisibilityIndex(args.index, args.site, args.native)
    rows = index.query(args.eye, args.direction, args.distance, np.radians(args.half_angle),
                       np.radians(args.angle_margin), args.distance_margin, args.near_clip, args.size)
    args.output.write_text(json.dumps(index.residents(rows)), encoding='utf-8')

