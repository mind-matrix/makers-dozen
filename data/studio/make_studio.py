"""Writes studio.hdr: an equirectangular Radiance image of a photo studio for lighting the character creator.

The image's top row is straight up and its centre column looks along -Z, as JunkEngine's cook reads environment
images. The character creator turns the environment with its camera, so -Z is the backdrop behind the character and
+Z is behind the camera. Three soft boxes sit where the app's key, fill and rim lights come from
(examples/CharacterCreator/src/CreatorCharacter.cpp, STUDIO_LIGHTS), each giving a share of that light's illuminance
so that reflections line up with the direct light; walls, floor and ceiling replace the flat ambient light.

Run with any Python 3 and no packages: python data/studio/make_studio.py data/studio/studio.hdr
"""

import math
import struct
import sys

WIDTH = 512
HEIGHT = 256
EDGE = math.radians(4.0)
SHARE = 0.3

# (yaw, pitch, colour, illuminance) as STUDIO_LIGHTS has them, and each box's half width and half height in radians.
BOXES = [
    (0.55, -0.55, (1.0, 0.95, 0.88), 2.6, math.radians(22.0), math.radians(18.0)),
    (-0.9, -0.15, (0.82, 0.88, 1.0), 0.7, math.radians(30.0), math.radians(25.0)),
    (math.pi - 0.7, -0.45, (0.9, 0.94, 1.0), 2.2, math.radians(8.0), math.radians(35.0)),
]
FLOOR = (0.045, 0.043, 0.042)
WALL = (0.12, 0.12, 0.125)
CEILING = (0.2, 0.2, 0.21)


def direction(x, y):
    azimuth = ((x + 0.5) / WIDTH - 0.5) * 2.0 * math.pi
    polar = (y + 0.5) / HEIGHT * math.pi
    return (math.sin(polar) * math.sin(azimuth), math.cos(polar), -math.sin(polar) * math.cos(azimuth))


def source(yaw, pitch):
    return (math.cos(pitch) * math.sin(yaw), -math.sin(pitch), math.cos(pitch) * math.cos(yaw))


def box_frame(yaw, pitch):
    centre = source(yaw, pitch)
    right = (math.cos(yaw), 0.0, -math.sin(yaw))
    up = (
        centre[1] * right[2] - centre[2] * right[1],
        centre[2] * right[0] - centre[0] * right[2],
        centre[0] * right[1] - centre[1] * right[0],
    )
    return centre, right, up


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def smooth(edge_distance):
    t = min(max(edge_distance / EDGE + 0.5, 0.0), 1.0)
    return t * t * (3.0 - 2.0 * t)


def coverage(d, frame, half_width, half_height):
    centre, right, up = frame
    forward = dot(d, centre)
    if forward <= 0.0:
        return 0.0
    across = math.atan2(dot(d, right), forward)
    along = math.atan2(dot(d, up), forward)
    return smooth(half_width - abs(across)) * smooth(half_height - abs(along))


def radiance_of_boxes():
    boxes = []
    for yaw, pitch, colour, lux, half_width, half_height in BOXES:
        frame = box_frame(yaw, pitch)
        solid_angle = 0.0
        for y in range(HEIGHT):
            texel_area = (2.0 * math.pi / WIDTH) * (math.pi / HEIGHT) * math.sin((y + 0.5) / HEIGHT * math.pi)
            for x in range(WIDTH):
                d = direction(x, y)
                solid_angle += coverage(d, frame, half_width, half_height) * max(dot(d, frame[0]), 0.0) * texel_area
        scale = SHARE * lux / solid_angle
        boxes.append((frame, half_width, half_height, tuple(channel * scale for channel in colour)))
    return boxes


def background(d):
    height = d[1]
    if height < 0.0:
        blend = min(-height * 4.0, 1.0)
        return tuple(w + (f - w) * blend for w, f in zip(WALL, FLOOR))
    blend = height * height
    return tuple(w + (c - w) * blend for w, c in zip(WALL, CEILING))


def rgbe(colour):
    brightest = max(colour)
    if brightest < 1.0e-32:
        return bytes((0, 0, 0, 0))
    mantissa, exponent = math.frexp(brightest)
    scale = mantissa * 256.0 / brightest
    return bytes((int(colour[0] * scale), int(colour[1] * scale), int(colour[2] * scale), exponent + 128))


def run_length(channel):
    out = bytearray()
    i = 0
    while i < len(channel):
        run = 1
        while i + run < len(channel) and run < 127 and channel[i + run] == channel[i]:
            run += 1
        if run > 2:
            out += bytes((128 + run, channel[i]))
            i += run
            continue
        start = i
        while i < len(channel) and i - start < 128:
            if i + 2 < len(channel) and channel[i] == channel[i + 1] == channel[i + 2]:
                break
            i += 1
        out += bytes((i - start,)) + bytes(channel[start:i])
    return bytes(out)


def main(path):
    boxes = radiance_of_boxes()
    with open(path, "wb") as file:
        file.write(b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y %d +X %d\n" % (HEIGHT, WIDTH))
        for y in range(HEIGHT):
            row = []
            for x in range(WIDTH):
                d = direction(x, y)
                colour = list(background(d))
                for frame, half_width, half_height, light in boxes:
                    cover = coverage(d, frame, half_width, half_height)
                    colour = [c * (1.0 - cover) + l * cover for c, l in zip(colour, light)]
                row.append(rgbe(colour))
            file.write(struct.pack(">BBH", 2, 2, WIDTH))
            for channel in range(4):
                file.write(run_length([pixel[channel] for pixel in row]))


if __name__ == "__main__":
    main(sys.argv[1])
