"""Writes Tests/Fixtures/layered-rig.gltf (RFC 0027's fixture): a small skinned rig, a root, a pelvis with two legs
(thigh and shin each), a spine and chest with two arms and a head, and three clips: Walk and Dig move every joint
differently (rotations on every joint, translations on the root and pelvis, scales on the chest and head), Wave moves
two joints only. One triangle a joint, bound to it alone. The skin's joints are in another order than the nodes, and the
mesh node has no name. Everything in one embedded base64 buffer.

    python Tests/Fixtures/layered-rig.py Tests/Fixtures/layered-rig.gltf
    python Tests/Fixtures/layered-rig.py --negate-dig Tests/Fixtures/layered-rig-negated-dig.gltf
    python Tests/Fixtures/layered-rig.py --bent Tests/Fixtures/layered-rig-bent.gltf

--negate-dig writes each of Dig's rotation keys as -q (the same rotation from the other hemisphere), and changes
nothing else. A Walk and a Dig rotation then have a dot product below 0 where the first file's is above, so their blends
take the shortest slerp's flip (the first file's never do), and the palettes stay the same.

--bent (the pose node overrides' fixture, since 0.46.0) writes the same rig with three clips: Walk as above, WalkBent,
Walk with the Spine's and the Chest's channels replaced by constant ones (a translation, a rotation and a scale each,
one key at time 0), and WalkShin, Walk with ShinL's rotation replaced by a constant one. So Walk with those nodes
overridden by the constants poses as WalkBent or WalkShin does.

Tests/btbh_gpu_animation_layers_test.c names the nodes, parents and joints this writes."""

import base64
import json
import math
import struct
import sys

# name, parent, rest translation (rest rotations are the identity, scales 1)
NODES = [
    ("Root", None, (0.0, 0.0, 0.0)),
    ("Pelvis", 0, (0.0, 1.0, 0.0)),
    ("ThighL", 1, (0.2, -0.1, 0.0)),
    ("ShinL", 2, (0.0, -0.45, 0.0)),
    ("ThighR", 1, (-0.2, -0.1, 0.0)),
    ("ShinR", 4, (0.0, -0.45, 0.0)),
    ("Spine", 1, (0.0, 0.2, 0.0)),
    ("Chest", 6, (0.0, 0.3, 0.0)),
    ("ArmL", 7, (0.3, 0.1, 0.0)),
    ("ArmR", 7, (-0.3, 0.1, 0.0)),
    ("Head", 7, (0.0, 0.3, 0.0)),
]
JOINT_NODES = [0, 1, 6, 7, 10, 8, 9, 2, 3, 4, 5]
AXES = [(1, 0, 0), (0, 1, 0), (0, 0, 1), (1, 1, 0), (0, 1, 1), (1, 0, 1), (1, 1, 1), (1, -1, 0), (0, 1, -1),
        (-1, 0, 1), (1, 2, 3)]


def world_position(node):
    x = y = z = 0.0
    while node is not None:
        name, parent, (tx, ty, tz) = NODES[node]
        x, y, z = x + tx, y + ty, z + tz
        node = parent
    return x, y, z


def quaternion(axis, degrees):
    length = math.sqrt(sum(c * c for c in axis))
    half = math.radians(degrees) * 0.5
    s = math.sin(half) / length
    return (axis[0] * s, axis[1] * s, axis[2] * s, math.cos(half))


class Buffer:
    def __init__(self):
        self.data = bytearray()
        self.views = []
        self.accessors = []

    def add(self, fmt, values, component_type, kind, count, minmax=None, target=None):
        while len(self.data) % 4:
            self.data.append(0)
        offset = len(self.data)
        self.data += struct.pack("<" + fmt * (len(values)), *values)
        view = {"buffer": 0, "byteOffset": offset, "byteLength": len(self.data) - offset}
        if target is not None:
            view["target"] = target
        self.views.append(view)
        accessor = {"bufferView": len(self.views) - 1, "componentType": component_type, "count": count, "type": kind}
        if minmax is not None:
            accessor["min"], accessor["max"] = minmax
        self.accessors.append(accessor)
        return len(self.accessors) - 1

    def floats(self, values, kind, count, minmax=None, target=None):
        return self.add("f", values, 5126, kind, count, minmax, target)


def main(path, negate_dig=False, bent=False):
    buffer = Buffer()
    # The mesh: a triangle at each joint's rest position, bound to that joint alone.
    positions, joints, weights = [], [], []
    for joint, node in enumerate(JOINT_NODES):
        x, y, z = world_position(node)
        for dx, dy in ((-0.05, 0.0), (0.05, 0.0), (0.0, 0.08)):
            positions += [x + dx, y + dy, z]
            joints += [joint, 0, 0, 0]
            weights += [1.0, 0.0, 0.0, 0.0]
    vertex_count = len(positions) // 3
    lows = [min(positions[i::3]) for i in range(3)]
    highs = [max(positions[i::3]) for i in range(3)]
    position_accessor = buffer.floats(positions, "VEC3", vertex_count, (lows, highs), 34962)
    joint_accessor = buffer.add("B", joints, 5121, "VEC4", vertex_count, None, 34962)
    weight_accessor = buffer.floats(weights, "VEC4", vertex_count, None, 34962)
    inverse_binds = []
    for node in JOINT_NODES:
        x, y, z = world_position(node)
        inverse_binds += [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -x, -y, -z, 1]
    inverse_bind_accessor = buffer.floats(inverse_binds, "MAT4", len(JOINT_NODES))

    def clip(name, clip_index, times, rotated, translated, scaled, constants=()):
        input_accessor = buffer.floats(times, "SCALAR", len(times), ([times[0]], [times[-1]]))
        samplers, channels = [], []

        def channel(node, path, values, kind, source=input_accessor, count=len(times)):
            output = buffer.floats(values, kind, count)
            samplers.append({"input": source, "interpolation": "LINEAR", "output": output})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": path}})

        for node in rotated:
            values = []
            for key in range(len(times)):
                # 35 to 90 degrees, one sign a track (never near the identity between keys)
                degrees = (35 + (13 * node + 29 * clip_index + 37 * key) % 56) * (-1) ** (node + clip_index)
                q = quaternion(AXES[(node + 3 * clip_index) % len(AXES)], degrees)
                values += [-c for c in q] if negate_dig and name == "Dig" else q
            channel(node, "rotation", values, "VEC4")
        for node, keys in translated:
            channel(node, "translation", [c for key in keys for c in key], "VEC3")
        for node, keys in scaled:
            channel(node, "scale", [c for key in keys for c in key], "VEC3")
        if constants:
            one_key = buffer.floats([0.0], "SCALAR", 1, ([0.0], [0.0]))
            for node, path, value in constants:
                channel(node, path, list(value), "VEC4" if path == "rotation" else "VEC3", one_key, 1)
        return {"name": name, "samplers": samplers, "channels": channels}

    every = list(range(len(NODES)))
    walk_translated = [(0, [(0, 0, 0), (0, 0, 0.5), (0, 0, 1.0)]), (1, [(0, 1, 0), (0, 1.05, 0.02), (0, 1, 0)])]
    if bent:
        spine, chest, shin = 6, 7, 3
        animations = [
            clip("Walk", 0, [0.0, 0.5, 1.0], every, walk_translated, []),
            clip("WalkBent", 0, [0.0, 0.5, 1.0], [n for n in every if n not in (spine, chest)], walk_translated, [],
                 [(spine, "translation", (0.04, 0.23, -0.02)), (spine, "rotation", quaternion((1, 0, 1), 38)),
                  (spine, "scale", (1.1, 0.95, 1.0)), (chest, "translation", (0.01, 0.31, 0.02)),
                  (chest, "rotation", quaternion((0, 1, 1), -52)), (chest, "scale", (0.9, 1.05, 1.1))]),
            clip("WalkShin", 0, [0.0, 0.5, 1.0], [n for n in every if n != shin], walk_translated, [],
                 [(shin, "rotation", quaternion((1, 2, 3), 61))]),
        ]
    animations = animations if bent else [
        clip("Walk", 0, [0.0, 0.5, 1.0], every,
             [(0, [(0, 0, 0), (0, 0, 0.5), (0, 0, 1.0)]), (1, [(0, 1, 0), (0, 1.05, 0.02), (0, 1, 0)])], []),
        clip("Dig", 1, [0.0, 0.4, 1.2], every,
             [(1, [(0, 1, 0), (0, 0.8, 0.1), (0, 0.9, 0)])],
             [(7, [(1, 1, 1), (1.1, 0.9, 1.05), (1, 1, 1)]), (10, [(1, 1, 1), (1.2, 1.2, 1.2), (0.9, 0.9, 0.9)])]),
        clip("Wave", 2, [0.0, 1.0], [8, 10], [], []),
    ]

    nodes = []
    for index, (name, parent, translation) in enumerate(NODES):
        node = {"name": name}
        if any(translation):
            node["translation"] = list(translation)
        children = [child for child, (_, p, _) in enumerate(NODES) if p == index]
        if children:
            node["children"] = children
        nodes.append(node)
    nodes.append({"mesh": 0, "skin": 0})  # no name

    gltf = {
        "asset": {"version": "2.0", "generator": "RFC 0027's layered rig"},
        "scene": 0,
        "scenes": [{"nodes": [0, len(NODES)]}],
        "nodes": nodes,
        "meshes": [{"name": "Body", "primitives": [{"attributes": {
            "POSITION": position_accessor, "JOINTS_0": joint_accessor, "WEIGHTS_0": weight_accessor}}]}],
        "skins": [{"joints": JOINT_NODES, "inverseBindMatrices": inverse_bind_accessor, "skeleton": 0}],
        "animations": animations,
        "accessors": buffer.accessors,
        "bufferViews": buffer.views,
        "buffers": [{"byteLength": len(buffer.data),
                     "uri": "data:application/octet-stream;base64," + base64.b64encode(bytes(buffer.data)).decode()}],
    }
    # One line an entry: small, and still a diff a reviewer can read.
    text = json.dumps(gltf, separators=(",", ":"))
    for key in ('"nodes":[{', '"accessors":[', '"bufferViews":[', '"animations":[', '"buffers":[', '"skins":[',
                '"meshes":['):
        text = text.replace(key, key + "\n")
    text = text.replace("},{", "},\n{")
    with open(path, "w", newline="\n") as file:
        file.write(text + "\n")


if __name__ == "__main__":
    if sys.argv[1:2] == ["--negate-dig"]:
        main(sys.argv[2], negate_dig=True)
    elif sys.argv[1:2] == ["--bent"]:
        main(sys.argv[2], bent=True)
    else:
        main(sys.argv[1])
