"""Conservative, direction-independent occupancy for a small camera movement region."""
import argparse
import itertools
from pathlib import Path
import json
import zipfile

import numpy as np

from bake_visibility import collect_faces
from visibility_query import VisibilityIndex


def face_basis():
    world = np.eye(3)
    for axis in range(3):
        for sign in (-1, 1):
            yield np.column_stack((world[(axis + 1) % 3], world[(axis + 2) % 3], sign * world[axis]))


def depth_tiles(triangles, viewer, radius, resolution, guard):
    # Each covered tile lies inside the projected triangle from every eye in the region.
    # For a fixed ray its possible origins form a convex triangular prism.
    depth = np.full((resolution, resolution), np.inf)
    offsets = np.array(list(itertools.product((-radius, radius), repeat=3)))
    for triangle in triangles:
        rel = triangle - viewer
        if rel[:, 2].min() - radius <= guard:
            continue
        projected = rel[None] - offsets[:, None]
        xy = (projected[..., :2] / projected[..., 2:] + 1) * (resolution / 2)
        lo = np.maximum(np.ceil(xy.min(axis=1).max(axis=0)), 0).astype(int)
        hi = np.minimum(np.floor(xy.max(axis=1).min(axis=0)), resolution).astype(int)
        if np.any(lo >= hi):
            continue
        y, x = np.ogrid[lo[1]:hi[1], lo[0]:hi[0]]
        keep = np.ones((hi[1]-lo[1], hi[0]-lo[0]), dtype=bool)
        for polygon in xy:
            edges = np.roll(polygon, -1, axis=0) - polygon
            orientation = np.sign(edges[0,0]*edges[1,1] - edges[0,1]*edges[1,0])
            if orientation == 0:
                keep[:] = False
                break
            for (px, py), (dx, dy) in zip(polygon, edges):
                nx, ny = -orientation*dy, orientation*dx
                # Minimum of the edge equation over the entire square.
                keep &= nx*(x-px) + ny*(y-py) + min(0,nx) + min(0,ny) > 1e-7
        region = depth[lo[1]:hi[1], lo[0]:hi[0]]
        np.minimum(region, rel[:,2].max()+radius+1e-5, out=region, where=keep)
    return depth


def face_survivors(lo, hi, depths):
    resolution = len(depths)
    front = hi[:, 2]
    touches = ((front > 0) & (lo[:, 0] <= front) & (hi[:, 0] >= -front) &
               (lo[:, 1] <= front) & (hi[:, 1] >= -front))
    # Boxes crossing the eye plane cannot be rejected using projected bounds.
    result = touches & (lo[:,2] <= 0)
    for i in np.flatnonzero(touches & (lo[:,2] > 0)):
        znear, zfar = lo[i,2], hi[i,2]
        lower = np.minimum(lo[i,:2]/znear, lo[i,:2]/zfar)
        upper = np.maximum(hi[i,:2]/znear, hi[i,:2]/zfar)
        first = np.clip(np.floor((lower+1)*resolution/2-1e-7), 0, resolution-1).astype(int)
        last = np.clip(np.floor((upper+1)*resolution/2+1e-7), 0, resolution-1).astype(int)
        result[i] = np.any(depths[first[1]:last[1]+1, first[0]:last[0]+1] >= znear)
    return result


def bake_site(source, index, output, eye, radius, resolution):
    if radius < 0 or not 16 <= resolution <= 2048 or not np.isfinite(eye).all():
        raise ValueError('invalid bake region')
    with zipfile.ZipFile(source) as archive:
        manifest = json.loads(archive.read('manifest.json'))
        placements = json.loads(archive.read('placements.json'))
        if manifest['sourceSHA256'] != str(index.data['source']) or not np.array_equal(
                index.data['ids'], [r[0] for r in placements]):
            raise ValueError('visibility index and scene differ')
        faces = collect_faces(archive, manifest, 8.)
    lo = np.array([r[7] for r in placements])
    hi = np.array([r[8] for r in placements])
    centers = (hi + lo)/2 - eye
    half = (hi - lo)/2 + radius
    keep = np.zeros(len(centers), dtype=bool)
    guard = 4.
    for basis in face_basis():
        atlas = depth_tiles(faces @ basis, eye @ basis, radius, resolution, guard)
        c = centers @ basis
        h = half @ np.abs(basis)
        keep |= face_survivors(c-h, c+h, atlas)
    with output.with_suffix('.tmp').open('wb') as stream:
        np.savez_compressed(stream, eye=eye, radius=radius, guard=guard, keep=keep,
                            source=index.data['source'], ids=index.data['ids'])
    output.with_suffix('.tmp').replace(output)


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('source', type=Path)
    p.add_argument('index', type=Path)
    p.add_argument('output', type=Path)
    p.add_argument('--eye', type=float, nargs=3, required=True)
    p.add_argument('--radius', type=float, default=1.)
    p.add_argument('--resolution', type=int, default=256)
    args = p.parse_args()
    bake_site(args.source, VisibilityIndex(args.index), args.output, np.array(args.eye),
              args.radius, args.resolution)

