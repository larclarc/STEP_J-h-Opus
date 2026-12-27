"""Independent Ogg fixture/CRC checks; also exercise actual FFmpeg Opus if present."""
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def crc(data):
    value = 0
    for byte in data:
        value ^= byte << 24
        for _ in range(8):
            value = ((value << 1) ^ (0x04C11DB7 if value & 0x80000000 else 0)) & 0xFFFFFFFF
    return value


def page(flags, granule, serial, seq, lace, body):
    assert sum(lace) == len(body)
    data = bytearray(struct.pack('<4sBBQIIIB', b'OggS', 0, flags, granule,
                                 serial, seq, 0, len(lace)) + bytes(lace) + body)
    struct.pack_into('<I', data, 22, crc(data))
    return bytes(data)


def packet_pages(packet, serial, seq):
    lace = [255] * (len(packet) // 255) + [len(packet) % 255]
    result = []
    pos = 0
    while lace:
        current, lace = lace[:255], lace[255:]
        size = sum(current)
        result.append(page(1 if result else 0, 2**64 - 1 if lace else 0,
                           serial, seq + len(result), current, packet[pos:pos + size]))
        pos += size
    return result


def tags(comments, vendor=b'fixture vendor', tail=b'\x01extension\x00'):
    return (b'OpusTags' + struct.pack('<I', len(vendor)) + vendor
            + struct.pack('<I', len(comments))
            + b''.join(struct.pack('<I', len(c)) + c for c in comments) + tail)


def fixture(comments, tail=b'\x01extension\x00'):
    serial = 0x12345678
    head = b'OpusHead' + struct.pack('<BBHIhB', 1, 1, 312, 48000, 0, 0)
    pages = [page(2, 0, serial, 0, [len(head)], head)]
    pages += packet_pages(tags(comments, tail=tail), serial, 1)
    # A small Opus silence packet is enough to exercise page preservation.
    packet = b'\xf8\xff\xfe'
    pages.append(page(0, 960, serial, len(pages), [len(packet)], packet))
    pages.append(page(4, 1920, serial, len(pages), [len(packet)], packet))
    return b''.join(pages)


def read_pages(data):
    pages = []
    pos = 0
    while pos < len(data):
        assert data[pos:pos + 4] == b'OggS'
        n = data[pos + 26]
        end = pos + 27 + n + sum(data[pos + 27:pos + 27 + n])
        raw = data[pos:end]
        assert len(raw) == end - pos
        expected = struct.unpack_from('<I', raw, 22)[0]
        assert crc(raw[:22] + b'\0' * 4 + raw[26:]) == expected
        assert struct.unpack_from('<I', raw, 18)[0] == len(pages)
        pages.append(raw)
        pos = end
    return pages


def inspect(data):
    pages = read_pages(data)
    packet = bytearray()
    i = 1
    while True:
        p = pages[i]
        packet += p[27 + p[26]:]
        i += 1
        if p[26] and p[26 + p[26]] < 255:
            break
    assert packet[:8] == b'OpusTags'
    pos = 8

    def getint():
        nonlocal pos
        value = struct.unpack_from('<I', packet, pos)[0]
        pos += 4
        return value

    def getstr():
        nonlocal pos
        size = getint()
        value = bytes(packet[pos:pos + size])
        pos += size
        return value

    vendor = getstr()
    values = [getstr() for _ in range(getint())]
    # Ignore only page sequence and page CRC on audio pages.
    audio = [p[:18] + p[26:] for p in pages[i:]]
    return pages[0], vendor, values, bytes(packet[pos:]), audio, i


def main():
    exe = Path(sys.argv[1]).resolve()
    original_comments = [b'title=old', b'ARTIST=first', b'artist=second', b'TRACKNUMBER=1',
                         b'X-CUSTOM=unchanged', b'R128_TRACK_GAIN=-12', b'DESCRIPTION=description']
    with tempfile.TemporaryDirectory(prefix='ste-opus-') as tmp:
        root = Path(tmp)
        src, dest, updates = [root / n for n in ('in.opus', 'out.opus', 'updates.txt')]

        def run(data, changes, expected=0):
            src.write_bytes(data)
            updates.write_bytes(''.join(k + '\n' + v + '\n' for k, v in changes).encode('utf-8'))
            result = subprocess.run([str(exe), str(src), str(dest), str(updates)])
            assert result.returncode == expected, (changes[:1], result.returncode, expected)
            assert src.read_bytes() == data
            if expected:
                assert not dest.exists()
                return None
            out = dest.read_bytes()
            dest.unlink()
            return out

        original = fixture(original_comments)
        before = inspect(original)
        title = '\u65e5\u672c\u8a9e\u30bf\u30a4\u30c8\u30eb'
        changed = run(original, [('TITLE', title), ('TRACKNUMBER', '007')])
        after = inspect(changed)
        assert before[:2] == after[:2] and before[3:5] == after[3:5]
        assert after[2] == [c for c in original_comments if c not in (b'title=old', b'TRACKNUMBER=1')] + [
            b'TITLE=' + title.encode(), b'TRACKNUMBER=007']
        run(changed, [('TITLE', title)], 2)
        deleted = inspect(run(changed, [('TITLE', ''), ('COMMENT', 'new')]))
        assert not any(c.lower().startswith(b'title=') for c in deleted[2])
        assert b'DESCRIPTION=new' in deleted[2]
        assert deleted[4] == before[4]

        # Grow across an Ogg page boundary, then shrink again; also exact 65025-byte lacing.
        grown = run(original, [('TITLE', 'x' * 70000)])
        assert inspect(grown)[5] > before[5]
        shrunk = inspect(run(grown, [('TITLE', 'small')]))
        assert shrunk[5] == before[5] and shrunk[4] == before[4]
        exact_comments = [b'TITLE=A']
        tail = b'\0' * (65025 - len(tags(exact_comments, tail=b'')))
        exact = fixture(exact_comments, tail)
        assert inspect(exact)[5] == 3
        assert inspect(run(exact, [('TITLE', 'B')]))[3] == tail

        empty = fixture([])
        assert inspect(run(empty, [('TITLE', title), ('TRACKNUMBER', '01')]))[2] == [
            b'TITLE=' + title.encode(), b'TRACKNUMBER=01']
        malformed = bytearray(original)
        malformed[-1] ^= 1
        run(bytes(malformed), [('TITLE', 'new')], 1)
        run(original[:-1], [('TITLE', 'new')], 1)
        run(original + original, [('TITLE', 'new')], 1)
        print('Synthetic Ogg Opus tests: passed')

        if shutil.which('ffmpeg'):
            for channels, layout in [(1, 'mono'), (2, 'stereo')]:
                real = root / f'ffmpeg-{channels}.opus'
                subprocess.run(['ffmpeg', '-v', 'error', '-f', 'lavfi', '-i',
                                f'anullsrc=r=48000:cl={layout}', '-t', '0.25', '-c:a', 'libopus',
                                '-metadata', 'title=old', '-metadata', 'artist=keep', str(real)], check=True)
                data = real.read_bytes()
                modified = run(data, [('TITLE', title), ('TRACKNUMBER', '01')])
                assert inspect(data)[0:2] == inspect(modified)[0:2]
                assert inspect(data)[4] == inspect(modified)[4]
                rewritten = root / f'ffmpeg-{channels}-changed.opus'
                rewritten.write_bytes(modified)
                def pcm(path):
                    return subprocess.check_output(['ffmpeg', '-v', 'error', '-i', str(path),
                                                    '-f', 's16le', '-acodec', 'pcm_s16le', '-'])
                assert pcm(real) == pcm(rewritten)
            print('Real FFmpeg mono/stereo Opus tests: passed (identical decoded PCM)')
        else:
            print('FFmpeg not installed: real-file tests skipped')


if __name__ == '__main__':
    main()
