"""Build a distance index and conservative directional shadows from opaque GLB faces."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import zipfile

import numpy as np


def array(doc, buffers, index):
    accessor = doc['accessors'][index]
    view = doc['bufferViews'][accessor['bufferView']]
    dtype = np.dtype({5126: '<f4', 5125: '<u4', 5123: '<u2', 5121: 'u1'}[accessor['componentType']])
    width = {'SCALAR': 1, 'VEC3': 3}[accessor['type']]
    return np.ndarray((accessor['count'], width), dtype=dtype, buffer=buffers[view['buffer']],
                      offset=view.get('byteOffset', 0) + accessor.get('byteOffset', 0),
                      strides=(view.get('byteStride', width * dtype.itemsize), dtype.itemsize))


def collect_faces(archive, manifest, min_area):
    shared = {}
    triangles = []
    for cell in manifest['cells'].values():
        data = archive.read(cell['path'])
        if hashlib.sha256(data).hexdigest() != cell['sha256']:
            raise ValueError(cell['path'])
        length = struct.unpack_from('<I', data, 12)[0]
        doc = json.loads(data[20:20 + length])
        buffers = []
        for buf in doc['buffers']:
            if 'uri' not in buf:
                buffers.append(memoryview(data)[28 + length:])
                continue
            uri = buf['uri'].removeprefix('../')
            if uri not in shared:
                binary = archive.read(uri)
                if hashlib.sha256(binary).hexdigest() != manifest['shared'][Path(uri).name]['sha256']:
                    raise ValueError(uri)
                shared[uri] = binary
            buffers.append(shared[uri])
        for node in doc['nodes']:
            if 'mesh' not in node:
                continue
            transform = np.array(node['matrix']).reshape(4, 4).T
            for prim in doc['meshes'][node['mesh']]['primitives']:
                mat = doc['materials'][prim['material']] if 'material' in prim else {}
                if prim.get('mode', 4) != 4 or mat.get('alphaMode', 'OPAQUE') != 'OPAQUE':
                    continue
                pos = doc['accessors'][prim['attributes']['POSITION']]
                extent = np.abs(transform[:3, :3]) @ (np.array(pos['max']) - pos['min'])
                if extent @ extent < 2 * min_area:
                    continue
                vertices = array(doc, buffers, prim['attributes']['POSITION'])
                faces = array(doc, buffers, prim['indices']).reshape(-1, 3)
                world = vertices @ transform[:3, :3].T + transform[:3, 3]
                tri = world[faces]
                area = np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1)
                triangles.extend(tri[area >= 2 * min_area])
    return np.asarray(triangles, dtype=float).reshape(-1, 3, 3)


def shadows(center, half, triangles, count):
    # For every edge, a camera must be inside the shadow for ALL receiver corners.
    # The extremal slope over the AABB occurs at a corner (positive denominator).
    result = np.zeros((len(center), count, 4, 4), dtype=np.float64)
    if not len(triangles):
        return result
    centroid = triangles.mean(axis=1)
    normal = np.cross(triangles[:, 1] - triangles[:, 0], triangles[:, 2] - triangles[:, 0])
    double_area = np.linalg.norm(normal, axis=1)
    normal /= double_area[:, None]
    signs = np.array([[x,y,z] for x in (-1,1) for y in (-1,1) for z in (-1,1)])
    for start in range(0, len(center), 64):
        centers = center[start:start+64]
        extents = half[start:start+64]
        delta = centers[:, None] - centroid
        distance2 = np.einsum('bti,bti->bt', delta, delta)
        height = np.einsum('bti,ti->bt', delta, normal)
        clearance = np.abs(height) - extents @ np.abs(normal).T
        score = np.where(clearance > 0.01, double_area / (1 + distance2), -1)
        k = min(count, len(triangles))
        ids = np.argpartition(score, -k, axis=1)[:, -k:]
        tri = triangles[ids]
        side = np.sign(np.take_along_axis(height, ids, axis=1))
        axis = normal[ids] * side[..., None]
        corners = centers[:, None, :] + extents[:, None, :] * signs
        rel = corners[:, None, :, :] - tri[:, :, 0, None, :]
        depth = np.einsum('bkci,bki->bkc', rel, axis)
        valid = np.min(depth, axis=-1) > 0.01
        planes = result[start:start+len(centers), :k]
        planes[:, :, 0, :3] = -axis
        planes[:, :, 0, 3] = np.einsum('bki,bki->bk', axis, tri[:, :, 0])
        for edge in range(3):
            anchor = tri[:, :, edge]
            inward = np.cross(normal[ids], tri[:, :, (edge+1)%3] - anchor)
            inward /= np.linalg.norm(inward, axis=-1, keepdims=True)
            offset = corners[:, None, :, :] - anchor[:, :, None, :]
            slope = np.min(np.einsum('bkci,bki->bkc', offset, inward) /
                           np.where(valid[..., None], depth, 1), axis=-1)
            plane = inward - slope[..., None] * axis
            plane /= np.linalg.norm(plane, axis=-1, keepdims=True)
            planes[:, :, edge+1, :3] = plane
            planes[:, :, edge+1, 3] = -np.einsum('bki,bki->bk', plane, anchor)
        planes[~valid] = 0
    return result


def bake(source, output, min_area=80, blockers=8):
    with zipfile.ZipFile(source) as archive:
        manifest = json.loads(archive.read('manifest.json'))
        rows = json.loads(archive.read('placements.json'))
        faces = collect_faces(archive, manifest, min_area)
    lo = np.array([r[7] for r in rows])
    hi = np.array([r[8] for r in rows])
    center = (lo + hi) / 2
    half = (hi - lo) / 2
    area_keys, areas = np.unique(np.floor(center / (manifest['grid']['widthM'] * 4)),
                                 axis=0, return_inverse=True)
    areas = areas.reshape(-1)
    area_lo = np.full((len(area_keys), 3), np.inf)
    area_hi = -area_lo
    np.minimum.at(area_lo, areas, lo)
    np.maximum.at(area_hi, areas, hi)
    planes = shadows(center, half, faces, blockers)
    temp = output.with_suffix('.tmp')
    with temp.open('wb') as handle:
        np.savez_compressed(handle, center=center, radius=np.linalg.norm(half, axis=1),
                            area=areas, area_center=(area_lo+area_hi)/2,
                            area_radius=np.linalg.norm((area_hi-area_lo)/2, axis=1),
                            planes=planes, ids=[r[0] for r in rows], owner=[r[6] for r in rows],
                            source=manifest['sourceSHA256'])
    temp.replace(output)
    print(f'{len(area_keys)} areas, {len(rows)} placements, {len(faces)} opaque faces')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    bake(args.source, args.output)

