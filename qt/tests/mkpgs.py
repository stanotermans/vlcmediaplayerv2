# A small Blu-ray subtitle (PGS, .sup) for the image_subs test (#174; FFmpeg can't write one): a white box over the middle of
# the lower part of a 640 × 360 picture (300 × 40 at 170, 280), 0.95 s of each second, from 1 s on
import struct, sys

def pgs_file(path):
    seg = lambda t, typ, b: b'PG' + struct.pack('>IIBH', int(t * 90000), 0, typ, len(b)) + b
    comp = lambda n, state, objs: struct.pack('>HHBHBBBB', 640, 360, 0x10, n, state, 0, 0, objs) + struct.pack('>HBBHH', 0, 0, 0, 170, 280) * objs
    wds = bytes([1, 0]) + struct.pack('>HHHH', 170, 280, 300, 40)
    rle = (b'\x00' + bytes([0xC0 | (300 >> 8), 300 & 255, 1]) + b'\x00\x00') * 40
    ods = struct.pack('>HBB', 0, 0, 0xC0) + (len(rle) + 4).to_bytes(3, 'big') + struct.pack('>HH', 300, 40) + rle
    o = b''
    for k in range(20):
        o += seg(1 + k, 0x16, comp(k, 0x80, 1)) + seg(1 + k, 0x17, wds) + seg(1 + k, 0x14, bytes([0, 0, 1, 235, 128, 128, 255])) + seg(1 + k, 0x15, ods) + seg(1 + k, 0x80, b'')
        o += seg(1.95 + k, 0x16, comp(100 + k, 0, 0)) + seg(1.95 + k, 0x17, wds) + seg(1.95 + k, 0x80, b'')
    with open(path, 'wb') as f: f.write(o)

if __name__ == '__main__': pgs_file(sys.argv[1])
