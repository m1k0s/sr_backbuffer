#!/usr/bin/env python3
"""Writes apps/content/meshes/mannequin.h: a jointed wooden artist's mannequin, the test scenes'
stand-in figure until an exported character replaces it.

Every part is lathed: a profile of (distance along an axis, radius) swept round the axis, each
band between two rings one strip, the ends closed by flat discs. Parts are smooth on their own
(normals averaged over their sides' faces), hard against each other and their caps. Three
submeshes, as an exported character has: the wood, untextured, with vertex colours; a vest and
boots, textured and modulated. It stands on y = 0, about 1.7 tall, facing +z.

Usage: tools/make_mannequin.py [output] (apps/content/meshes/mannequin.h by default)
"""
import math
import os
import sys

FIXED_SHIFT = 12
# Sides of a lathed part: limbs and joints have 6, the body and head 8.
SIDES = 6

# Colours (red, green, blue, alpha), by index.
WOOD = 0
JOINT = 1
WHITE = 2
COLORS = [(214, 168, 112, 255), (160, 112, 68, 255), (255, 255, 255, 255)]


def sub(a, b): return [a[i] - b[i] for i in range(3)]
def add(a, b): return [a[i] + b[i] for i in range(3)]
def mul(a, s): return [a[i] * s for i in range(3)]
def dot(a, b): return sum(a[i] * b[i] for i in range(3))
def cross(a, b): return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def unit(a):
    length = math.sqrt(dot(a, a))
    return mul(a, 1.0 / length) if length > 0 else [0.0, 0.0, 0.0]


def basis(axis):
    """Two unit vectors at right angles to axis and to each other."""
    helper = [0.0, 0.0, 1.0] if abs(axis[1]) > 0.9 or abs(axis[0]) > 0.9 else [0.0, 1.0, 0.0]
    if abs(axis[2]) > 0.9:
        helper = [0.0, 1.0, 0.0]
    u = unit(cross(helper, axis))
    return u, cross(axis, u)


class Mesh:
    def __init__(self):
        self.positions = []
        self.normals = []
        self.texcoords = [(0.0, 0.0)]
        self.submeshes = {}

    def strip(self, submesh, vertices):
        self.submeshes.setdefault(submesh, []).append(vertices)


def lathe(mesh, submesh, start, end, profile, color, scale=(1.0, 1.0, 1.0), textured=False, sides=SIDES):
    """profile: (fraction of the way from start to end, radius) from the start's end on."""
    axis_vector = sub(end, start)
    length = math.sqrt(dot(axis_vector, axis_vector))
    axis = mul(axis_vector, 1.0 / length)
    u, w = basis(axis)
    rings = []
    for t, r in profile:
        ring = []
        for s in range(sides):
            a = 2 * math.pi * s / sides
            offset = add(mul(u, r * math.cos(a)), mul(w, r * math.sin(a)))
            p = add(start, add(mul(axis_vector, t), offset))
            # A part's own scale, about the axis's start, for flattened parts.
            p = [start[i] + (p[i] - start[i]) * scale[i] for i in range(3)]
            ring.append(len(mesh.positions))
            mesh.positions.append(p)
        rings.append(ring)

    # The sides' normals: the faces' around each position, area-weighted.
    sums = {}
    bands = []
    for i in range(len(rings) - 1):
        quads = []
        for s in range(sides):
            a0, a1 = rings[i][s], rings[i][(s + 1) % sides]
            b0, b1 = rings[i + 1][s], rings[i + 1][(s + 1) % sides]
            for tri in ((a0, a1, b0), (a1, b1, b0)):
                p0, p1, p2 = (mesh.positions[k] for k in tri)
                n = cross(sub(p1, p0), sub(p2, p0))
                for k in tri:
                    sums[k] = add(sums.get(k, [0.0, 0.0, 0.0]), n)
            quads.append(s)
        bands.append(i)

    normal_of = {}
    for k, n in sums.items():
        # Outwards: away from the axis, or along it at the ends.
        normal_of[k] = len(mesh.normals)
        mesh.normals.append(unit(n))

    texcoord_base = len(mesh.texcoords)
    if textured:
        for i in range(len(rings)):
            for s in range(sides + 1):
                mesh.texcoords.append((s / sides, i / (len(rings) - 1)))

    def texcoord(i, s):
        return texcoord_base + i * (sides + 1) + s if textured else 0

    for i in bands:
        def band(pair):
            vertices = []
            for s in range(sides + 1):
                for ring_index in pair:
                    k = rings[ring_index][s % sides]
                    vertices.append((k, normal_of[k], texcoord(ring_index, s), color))
            return vertices
        vertices = band((i, i + 1))
        # Outwards: away from the axis at the band's first position.
        radial = sub(mesh.positions[vertices[0][0]], start)
        radial = sub(radial, mul(axis, dot(radial, axis)))
        if not faces(mesh, vertices, radial):
            vertices = band((i + 1, i))
        mesh.strip(submesh, vertices)

    # Flat discs at both ends, zig-zagged across: 0, 1, n-1, 2, n-2, ... or the mirror image,
    # 0, n-1, 1, n-2, 2, ..., which faces the other way.
    for ring_index, facing in ((0, mul(axis, -1.0)), (len(rings) - 1, axis)):
        ring = rings[ring_index]
        normal = len(mesh.normals)
        mesh.normals.append(unit([facing[i] / scale[i] for i in range(3)]))

        def disc(first, second):
            order = [0]
            lo, hi = 1, sides - 1
            while lo <= hi:
                order.append(first(lo, hi))
                if lo != hi:
                    order.append(second(lo, hi))
                lo += 1
                hi -= 1
            return [(ring[s], normal, 0, color) for s in order]
        vertices = disc(lambda lo, hi: lo, lambda lo, hi: hi)
        if not faces(mesh, vertices, mesh.normals[normal]):
            vertices = disc(lambda lo, hi: hi, lambda lo, hi: lo)
        mesh.strip(submesh, vertices)


def faces(mesh, vertices, direction):
    """Whether the strip's triangles are counter-clockwise seen from direction: its first
    triangle with any area, the strip's odd triangles counted with their first two swapped."""
    for i in range(len(vertices) - 2):
        p0, p1, p2 = (mesh.positions[v[0]] for v in vertices[i:i + 3])
        n = cross(sub(p1, p0), sub(p2, p0))
        if dot(n, n) > 1e-12:
            return (dot(n, direction) > 0) == (i % 2 == 0)
    return True


def sphere_profile(rings):
    """A sphere along its axis, of radius 1, from pole to pole, the poles cut off by small discs."""
    return [((1 - math.cos(a)) / 2, math.sin(a)) for a in (math.pi * (i + 0.5) / rings for i in range(rings))]


def scaled(profile, radius):
    return [(t, r * radius) for t, r in profile]


def sphere(mesh, submesh, center, radius, color, rings=6, stretch=1.0, sides=6):
    start = [center[0], center[1] - radius * stretch, center[2]]
    end = [center[0], center[1] + radius * stretch, center[2]]
    lathe(mesh, submesh, start, end, scaled(sphere_profile(rings), radius), color, sides=sides)


def build():
    mesh = Mesh()
    for side in (-1.0, 1.0):
        x = 0.11 * side
        # Boots, along z, textured: a sole and a toe cap on the vest's weave.
        lathe(mesh, 'boots', [x, 0.045, -0.07], [x, 0.045, 0.17],
              [(0.0, 0.045), (0.15, 0.06), (0.7, 0.058), (1.0, 0.035)], WHITE, scale=(1.0, 0.8, 1.0), textured=True)
        lathe(mesh, 'wood', [x, 0.07, 0.0], [x, 0.44, 0.0], [(0.0, 0.05), (0.5, 0.062), (1.0, 0.058)], WOOD)
        sphere(mesh, 'wood', [x, 0.475, 0.0], 0.062, JOINT, rings=4)
        lathe(mesh, 'wood', [x, 0.51, 0.0], [x, 0.84, 0.0], [(0.0, 0.065), (0.6, 0.085), (1.0, 0.09)], WOOD)
        sphere(mesh, 'wood', [x, 0.87, 0.0], 0.07, JOINT, rings=4)
        # Arms, hanging a little out from the body.
        sx = 0.235 * side
        sphere(mesh, 'wood', [sx, 1.33, 0.0], 0.062, JOINT, rings=4)
        lathe(mesh, 'wood', [sx + 0.005 * side, 1.29, 0.0], [sx + 0.03 * side, 1.07, 0.02], [(0.0, 0.05), (0.4, 0.052), (1.0, 0.042)], WOOD)
        sphere(mesh, 'wood', [sx + 0.033 * side, 1.04, 0.025], 0.045, JOINT, rings=4)
        lathe(mesh, 'wood', [sx + 0.036 * side, 1.01, 0.03], [sx + 0.05 * side, 0.81, 0.06], [(0.0, 0.042), (0.3, 0.044), (1.0, 0.032)], WOOD)
        sphere(mesh, 'wood', [sx + 0.055 * side, 0.75, 0.065], 0.042, WOOD, rings=4, stretch=1.5)
    # The hips, the vest over the chest (flattened front to back), the neck and the head.
    lathe(mesh, 'wood', [0.0, 0.84, 0.0], [0.0, 0.98, 0.0], [(0.0, 0.15), (0.5, 0.175), (1.0, 0.15)], WOOD, scale=(1.0, 1.0, 0.7), sides=8)
    lathe(mesh, 'vest', [0.0, 0.96, 0.0], [0.0, 1.38, 0.0],
          [(0.0, 0.14), (0.25, 0.135), (0.6, 0.17), (0.85, 0.185), (1.0, 0.15)], WHITE, scale=(1.15, 1.0, 0.7), textured=True, sides=8)
    lathe(mesh, 'wood', [0.0, 1.37, 0.0], [0.0, 1.47, 0.0], [(0.0, 0.05), (1.0, 0.042)], WOOD)
    sphere(mesh, 'wood', [0.0, 1.575, 0.01], 0.105, WOOD, rings=7, stretch=1.2, sides=8)
    return mesh


def texture(name, size, color_at):
    rows = []
    for y in range(size):
        rows.append(', '.join('sr_pixel(0xff%02x%02x%02x)' % color_at(x, y) for x in range(size)))
    return rows


def vest_texel(x, y):
    # A blue weave with a lighter band across the chest and darker side seams.
    base = (52, 92, 150) if (x + y) % 2 == 0 else (46, 82, 138)
    if 18 <= y <= 21:
        base = (196, 206, 220)
    if x in (0, 15, 16, 31):
        base = tuple(c * 3 // 4 for c in base)
    return base


def boot_texel(x, y):
    # Brown leather, a dark sole at one end and stitching along the sides.
    if y < 3:
        return (40, 30, 24)
    if x % 4 == 0 and y % 2 == 0:
        return (150, 110, 76)
    return (104, 70, 44) if (x // 2 + y) % 3 else (96, 64, 40)


def fixed(x):
    k = round(x * (1 << FIXED_SHIFT))
    return 'SR_FLOAT_TO_FIXED(%s)' % repr(k / (1 << FIXED_SHIFT)) if k != 0 else '0'


def material(name, diffuse_map):
    return [
        '    static const sr_3d_material_t %s PROGMEM = {' % name,
        '        .ambient = { SR_FLOAT_TO_FIXED(0.25), SR_FLOAT_TO_FIXED(0.25), SR_FLOAT_TO_FIXED(0.25) },',
        '        .diffuse = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },',
        '        .specular = { 0, 0, 0 },',
        '        .shininess = 0,',
        '        .alpha = SR_FIXED_1,',
        '        .diffuse_map = %s,' % ('&%s_backbuffer' % diffuse_map if diffuse_map else 'NULL'),
        '        .depth_mode = 0,',
        '        .texture_blend = SR_3D_TEXTURE_MODULATE,',
        '        .texture_wrap = 0,',
        '        .shading = SR_3D_SHADE_SMOOTH,',
        '        .culling = SR_3D_CULL_BACK,',
        '        .perspective = SR_3D_PERSPECTIVE_AFFINE,',
        '    };',
    ]


def pixmap(name, size, color_at):
    lines = ['    #define %s_pixmap_width %d' % (name, size), '    #define %s_pixmap_height %d' % (name, size),
             '    static const sr_pixel_t %s_pixmap[] PROGMEM = {' % name]
    lines += ['        %s,' % row for row in texture(name, size, color_at)]
    lines += ['    };',
              '    static const sr_backbuffer_t %s_backbuffer PROGMEM = {' % name,
              '        .buffer = (uint8_t*)%s_pixmap,' % name,
              '        .width = %s_pixmap_width,' % name,
              '        .height = %s_pixmap_height,' % name,
              '        .pitch = %s_pixmap_width * sizeof(*%s_pixmap),' % (name, name),
              '        .scissor_x0 = 0,',
              '        .scissor_y0 = 0,',
              '        .scissor_x1 = %s_pixmap_width - 1,' % name,
              '        .scissor_y1 = %s_pixmap_height - 1,' % name,
              '        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external),',
              '        .transparent = SR_PIXEL_MAGENTA,',
              '    };']
    return lines


def write(mesh, path):
    # The range: the smallest power of two that holds every position less the centre, which lies
    # on the range's steps.
    lows = [min(p[i] for p in mesh.positions) for i in range(3)]
    highs = [max(p[i] for p in mesh.positions) for i in range(3)]
    for n in range(-16, 16):
        step = 2.0 ** (n - 15)
        grid = max(step, 2.0 ** -FIXED_SHIFT)
        bias = [round((lows[i] + highs[i]) / 2 / grid) * grid for i in range(3)]
        if all(highs[i] - bias[i] <= 32767 * step and bias[i] - lows[i] <= 32768 * step for i in range(3)):
            break
    q = [[int(math.floor((p[i] - bias[i]) / step + 0.5)) for i in range(3)] for p in mesh.positions]
    # The box about the centre: each axis's farther end from it, rounded outwards to fixed point,
    # as sr_3d_mesh_compute_extents works it out.
    one = 1 << FIXED_SHIFT
    extents = [max(math.ceil(max(v[i] for v in q) * step * one), math.ceil(-min(v[i] for v in q) * step * one)) / one for i in range(3)]
    normals = [[max(-127, min(127, int(math.floor(c * 127 + 0.5)))) for c in n] for n in mesh.normals]

    # A single header, as the fonts and exported meshes are: MANNEQUIN_IMPLEMENTATION defines it.
    out = ['#ifndef MANNEQUIN_H_', '#define MANNEQUIN_H_', '',
           '#include "sr_3d.h"', '',
           '#ifdef  __cplusplus', 'extern "C" {', '#endif', '',
           '// A jointed wooden artist\'s mannequin, generated by tools/make_mannequin.py: the test',
           '// scenes\' stand-in figure. It stands on y = 0, about 1.7 tall, facing +z.',
           'const sr_3d_mesh_t* mannequin_mesh(void);', '',
           '#ifdef  __cplusplus', '}', '#endif', '',
           '#endif // MANNEQUIN_H_', '',
           '// Compiled once in the file that defines MANNEQUIN_IMPLEMENTATION,',
           '// however many of its includes reach this header.',
           '#if defined(MANNEQUIN_IMPLEMENTATION) && !defined(MANNEQUIN_IMPLEMENTED_)',
           '#define MANNEQUIN_IMPLEMENTED_', '',
           'const sr_3d_mesh_t* mannequin_mesh(void)', '{']
    out += pixmap('vest', 32, vest_texel)
    out += pixmap('boots', 16, boot_texel)
    out += material('wood', None) + material('vest', 'vest') + material('boots', 'boots')
    out += ['    static const int16_t positions[] PROGMEM = {']
    out += ['        %6d, %6d, %6d,' % tuple(v) for v in q]
    out += ['    };', '    static const int8_t normals[] PROGMEM = {']
    out += ['        %4d, %4d, %4d,' % tuple(n) for n in normals]
    out += ['    };', '    static const uint16_t texcoords[] PROGMEM = {']
    out += ['        SR_3D_FLOAT_TO_TEXCOORD(%s), SR_3D_FLOAT_TO_TEXCOORD(%s),' % (repr(round(u, 6)), repr(round(v, 6))) for u, v in mesh.texcoords]
    out += ['    };', '    static const uint8_t colors[] PROGMEM = {']
    out += ['        %3d, %3d, %3d, %3d,' % c for c in COLORS]
    out += ['    };']
    names = ['wood', 'vest', 'boots']
    for name in names:
        strips = mesh.submeshes[name]
        out += ['    static const sr_3d_vertex_t %s_strips[] PROGMEM = {' % name]
        for strip in strips:
            out += ['        ' + ', '.join('{ %d, %d, %d, %d }' % v for v in strip) + ',']
        out += ['    };', '    static const uint16_t %s_strip_lengths[] PROGMEM = {' % name]
        out += ['        ' + ', '.join(str(len(s)) for s in strips) + ',', '    };']
    out += ['    static const sr_3d_submesh_t submeshes[] PROGMEM = {']
    for name in names:
        out += ['        {',
                '            .strips = %s_strips, .strips_count = sizeof(%s_strips) / sizeof(*%s_strips),' % (name, name, name),
                '            .strip_lengths = %s_strip_lengths, .strip_lengths_count = sizeof(%s_strip_lengths) / sizeof(*%s_strip_lengths),' % (name, name, name),
                '            .material = &%s,' % name,
                '        },']
    out += ['    };',
            '    static const sr_3d_mesh_t mannequin PROGMEM = {',
            '        .positions = positions, .positions_count = sizeof(positions) / sizeof(*positions),',
            '        .positions_range_log2 = %d, .positions_center = { %s },' % (n, ', '.join(fixed(b) for b in bias)),
            '        .positions_extents = { %s },' % ', '.join(fixed(e) for e in extents),
            '        .normals = normals, .normals_count = sizeof(normals) / sizeof(*normals),',
            '        .texcoords0 = texcoords, .texcoords0_count = sizeof(texcoords) / sizeof(*texcoords),',
            '        .texcoords0_scale = SR_FIXED_1,',
            '        .colors = colors, .colors_count = sizeof(colors) / sizeof(*colors),',
            '        .submeshes = submeshes, .submeshes_count = sizeof(submeshes) / sizeof(*submeshes),',
            '    };',
            '    return &mannequin;',
            '}', '',
            '#endif // MANNEQUIN_IMPLEMENTATION', '']
    with open(path, 'w', newline='\n') as f:
        f.write('\n'.join(out))
    strip_vertices = sum(len(s) for ss in mesh.submeshes.values() for s in ss)
    triangles = sum(len(s) - 2 for ss in mesh.submeshes.values() for s in ss)
    print('%s: %d positions, %d normals, %d texture coordinates, %d strips, %d strip vertices, %d triangles' % (
        path, len(q), len(normals), len(mesh.texcoords), sum(len(ss) for ss in mesh.submeshes.values()), strip_vertices, triangles))


if __name__ == '__main__':
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    write(build(), sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, 'apps', 'content', 'meshes', 'mannequin.h'))
