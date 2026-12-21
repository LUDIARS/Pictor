"""Bake the fine occlusion fallback for one fixed Pictor capture with overscan."""
import argparse
import ctypes as ct
import hashlib
import json
from pathlib import Path
import struct
import zipfile

import numpy as np

from bake_visibility import array
from visibility_query import VisibilityIndex


def bake(args):
    index = VisibilityIndex(args.index, native=args.native)
    render = ct.CDLL(str(args.native)).partition_raster
    ptr = ct.c_void_p
    render.argtypes = [ptr, ct.c_uint32, ptr, ct.c_uint32, ct.c_int, ct.c_int, ct.c_int,
                       ct.c_double, ct.c_double, ptr, ptr]
    render.restype = ct.c_int
    eye = np.asarray(args.eye, dtype=float)
    forward = np.asarray(args.direction, dtype=float)
    forward /= np.linalg.norm(forward)
    right = np.cross(forward, [0.,1.,0.])
    if np.linalg.norm(right) < 1e-10:
        raise ValueError('capture requires a nonvertical direction')
    right /= np.linalg.norm(right)
    up = np.cross(right, forward)
    width, height = args.size
    if min(width,height) <= 0 or max(width,height) > 4096 or not 0 < args.fov < 160:
        raise ValueError('unsupported capture size or field of view')
    near, far = args.clip
    if not 0 < near < far:
        raise ValueError('invalid clipping distances')
    sy = np.tan(np.radians(args.fov/2))
    sx = sy*width/height
    half_angle = np.arctan(np.hypot(sx,sy))
    margin = np.radians(args.angle_margin)
    radial_distance = far/np.cos(half_angle)
    rows = index.query(eye, forward, radial_distance, half_angle, margin, args.distance_margin, near)
    residents = {key:set(ids) for key,ids in index.residents(rows).items()}
    # An odd multiplier samples the original pixel centers. Integer border preserves alignment.
    density = 3
    projection = (density*height/2)/sy
    pad = int(np.ceil(projection*(np.tan(half_angle+margin)-np.tan(half_angle))))
    w, h = density*width+2*pad, density*height+2*pad
    if w*h > 40_000_000:
        raise ValueError('overscan exceeds the offline sample budget')
    basis = np.column_stack((right/(sx*w/(density*width)), up/(sy*h/(density*height)), forward))
    depth = np.zeros((h,w),np.float32)
    ids = np.zeros((h,w),np.int32)
    keys = ['']
    uncertain = set()
    shared = {}
    with zipfile.ZipFile(args.source) as archive:
        manifest = json.loads(archive.read('manifest.json'))
        if manifest['sourceSHA256'] != index.data['source']:
            raise ValueError('wrong source for visibility index')
        for owner, keep in residents.items():
            entry = manifest['cells'][owner]
            raw = archive.read(entry['path'])
            if hashlib.sha256(raw).hexdigest() != entry['sha256']:
                raise ValueError(entry['path'])
            length = struct.unpack_from('<I', raw, 12)[0]
            doc = json.loads(raw[20:20+length])
            buffers = []
            for buf in doc['buffers']:
                if 'uri' not in buf:
                    buffers.append(memoryview(raw)[28+length:])
                    continue
                uri = buf['uri'].removeprefix('../')
                if uri not in shared:
                    binary = archive.read(uri)
                    if hashlib.sha256(binary).hexdigest() != manifest['shared'][Path(uri).name]['sha256']:
                        raise ValueError(uri)
                    shared[uri] = binary
                buffers.append(shared[uri])
            for node in doc['nodes']:
                key = node['extras']['id']
                if key not in keep or 'mesh' not in node:
                    continue
                matrix = np.array(node['matrix']).reshape(4,4).T
                rot = matrix[:3,:3].T @ basis
                offset = (matrix[:3,3]-eye) @ basis
                keys.append(key)
                for prim in doc['meshes'][node['mesh']]['primitives']:
                    material = doc['materials'][prim['material']] if 'material' in prim else {}
                    if prim.get('mode',4) != 4 or material.get('alphaMode','OPAQUE') != 'OPAQUE':
                        uncertain.add(key)
                        continue
                    positions = array(doc,buffers,prim['attributes']['POSITION'])
                    points = np.ascontiguousarray(positions @ rot + offset)
                    indices = np.ascontiguousarray(array(doc,buffers,prim['indices']),dtype=np.uint32)
                    if max(len(points),indices.size) > 0xffffffff:
                        raise ValueError('primitive exceeds raster limits')
                    rc = render(points.ctypes.data,len(points),indices.ctypes.data,indices.size,
                                len(keys)-1,w,h,near,far,depth.ctypes.data,ids.ctypes.data)
                    if rc:
                        raise ValueError(f'invalid primitive in {owner}')
    seen = uncertain.union(keys[i] for i in np.unique(ids) if i)
    keep = np.isin(index.data['ids'],list(seen))
    if args.surroundings:
        with np.load(args.surroundings,allow_pickle=False) as extra:
            if (extra['source'] != index.data['source'] or not np.array_equal(extra['ids'],index.data['ids'])
                    or not np.array_equal(extra['eye'],eye)):
                raise ValueError('surroundings do not belong to this capture')
            keep |= extra['keep']
    temp = args.output.with_suffix('.tmp')
    with temp.open('wb') as handle:
        np.savez_compressed(handle,eye=eye,radius=0.,guard=near/np.cos(half_angle+margin)+1e-8,
                            max_distance=radial_distance+args.distance_margin+1e-8,keep=keep,
                            source=index.data['source'],ids=index.data['ids'],direction=forward,
                            half_angle=half_angle,near_clip=near,visual_range=radial_distance,
                            raster_size=[width,height],angle_margin=margin)
    temp.replace(args.output)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    for key in ('source','index','output'):
        parser.add_argument(key,type=Path)
    parser.add_argument('--native',required=True,type=Path)
    parser.add_argument('--surroundings',type=Path)
    parser.add_argument('--eye',type=float,nargs=3,required=True)
    parser.add_argument('--direction',type=float,nargs=3,required=True)
    parser.add_argument('--fov',type=float,required=True)
    parser.add_argument('--size',type=int,nargs=2,default=[640,360])
    parser.add_argument('--clip',type=float,nargs=2,default=[1.,200.])
    parser.add_argument('--angle-margin',type=float,default=8.)
    parser.add_argument('--distance-margin',type=float,default=32.)
    bake(parser.parse_args())
