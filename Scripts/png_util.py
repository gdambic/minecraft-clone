"""PNG bez Unreala: dekodiranje, kodiranje i slaganje slika (koriste ga skripte za uvoz tekstura)."""

import struct
import zlib


def decode_png(data):
    """Vrati (sirina, visina, RGBA bajtovi) za PNG bez preplitanja: siva, RGB, paleta, s alfom ili bez."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("nije PNG")
    position = 8
    width = height = depth = color_type = 0
    compressed = b""
    palette = b""
    transparency = b""
    while position < len(data):
        length, kind = struct.unpack(">I4s", data[position:position + 8])
        body = data[position + 8:position + 8 + length]
        position += 12 + length
        if kind == b"IHDR":
            width, height, depth, color_type, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if interlace != 0 or depth not in (1, 2, 4, 8) or color_type not in (0, 2, 3, 4, 6):
                raise ValueError("nepodrzan PNG (dubina {0}, tip {1})".format(depth, color_type))
        elif kind == b"PLTE":
            palette = body
        elif kind == b"tRNS":
            transparency = body
        elif kind == b"IDAT":
            compressed += body

    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color_type]
    bits_per_pixel = channels * depth
    stride = (width * bits_per_pixel + 7) // 8
    step = max(1, bits_per_pixel // 8)

    raw = zlib.decompress(compressed)
    rows = []
    previous = bytearray(stride)
    offset = 0
    for _ in range(height):
        filter_type = raw[offset]
        line = bytearray(raw[offset + 1:offset + 1 + stride])
        offset += 1 + stride
        for index in range(stride):
            left = line[index - step] if index >= step else 0
            up = previous[index]
            up_left = previous[index - step] if index >= step else 0
            if filter_type == 1:
                line[index] = (line[index] + left) & 255
            elif filter_type == 2:
                line[index] = (line[index] + up) & 255
            elif filter_type == 3:
                line[index] = (line[index] + ((left + up) >> 1)) & 255
            elif filter_type == 4:
                estimate = left + up - up_left
                distances = (abs(estimate - left), abs(estimate - up), abs(estimate - up_left))
                nearest = (left, up, up_left)[distances.index(min(distances))]
                line[index] = (line[index] + nearest) & 255
        rows.append(line)
        previous = line

    def sample(line, x):
        """Uzorak x u retku za dubine manje od 8 bitova (siva ili paleta)."""
        shift = 8 - depth - (x * depth) % 8
        return (line[(x * depth) // 8] >> shift) & ((1 << depth) - 1)

    rgba = bytearray()
    for line in rows:
        for x in range(width):
            if color_type == 3:
                index = sample(line, x) if depth < 8 else line[x]
                alpha = transparency[index] if index < len(transparency) else 255
                rgba += palette[index * 3:index * 3 + 3] + bytes((alpha,))
            elif color_type == 0:
                value = sample(line, x) if depth < 8 else line[x]
                gray = value * 255 // ((1 << depth) - 1)
                alpha = 0 if len(transparency) >= 2 and value == struct.unpack(">H", transparency[:2])[0] else 255
                rgba += bytes((gray, gray, gray, alpha))
            elif color_type == 2:
                pixel = bytes(line[x * 3:x * 3 + 3])
                alpha = 0 if len(transparency) >= 6 and pixel == bytes(transparency[1:6:2]) else 255
                rgba += pixel + bytes((alpha,))
            elif color_type == 4:
                rgba += bytes((line[x * 2], line[x * 2], line[x * 2], line[x * 2 + 1]))
            else:
                rgba += bytes(line[x * 4:x * 4 + 4])
    return width, height, bytes(rgba)


def encode_png(width, height, rgba):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    raw = b"".join(b"\x00" + rgba[y * width * 4:(y + 1) * width * 4] for y in range(height))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def join_horizontally(images):
    """Slozi slike slijeva nadesno u jednu; nize slike stoje uz gornji rub, ispod njih je prozirno."""
    height = max(image[1] for image in images)
    width = sum(image[0] for image in images)
    rgba = bytearray()
    for y in range(height):
        for image_width, image_height, pixels in images:
            if y < image_height:
                rgba += pixels[y * image_width * 4:(y + 1) * image_width * 4]
            else:
                rgba += bytes(image_width * 4)
    return width, height, bytes(rgba)
