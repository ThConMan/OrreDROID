"""Battle Revolution's cries, as WAV files.

Each Pokémon's cry is a stream of its own on the disc, sound/sound/sNNN_<name>.brstm by National Pokédex number
(s387_naetoru.brstm is Turtwig's): an RSTM of two channels of DSP-ADPCM at 32000 Hz. cry_wav makes one a mono 16-bit
WAV at the same rate, the two channels' mean, with the silence after it left out (each stream is padded to a whole
number of tenths of a second or so). Battle Revolution's cries of the first three generations' Pokémon are the
Colosseum disc's own: they correlate best at exactly the same speed (Charmander 0.85, Pikachu 0.93, Mewtwo 0.89).
"""
import glob
import os
import struct

RATE = 32000
QUIET = 32            # a sample this loud or quieter, after the cry's last louder one, is the padding
TAIL = RATE // 20     # kept after the last loud sample: the end of its fade


def stream_path(files, number):
    """The cry's stream: make_models.py keeps it as cries/N.brstm, a whole extraction has it in sound/sound."""
    kept = os.path.join(files, 'cries', '%d.brstm' % number)
    if os.path.exists(kept):
        return kept
    found = sorted(glob.glob(os.path.join(files, 'sound', 'sound', 's%03d_*.brstm' % number)))
    return found[0] if found else None


def decode(data):
    """An RSTM's channels, each a list of 16-bit samples, and its rate."""
    if data[:4] != b'RSTM':
        raise ValueError('not a BRSTM')
    head = struct.unpack_from('>I', data, 0x10)[0]
    if data[head:head + 4] != b'HEAD':
        raise ValueError('a BRSTM without its HEAD')
    base = head + 8
    info = base + struct.unpack_from('>I', data, base + 4)[0]
    channels_at = base + struct.unpack_from('>I', data, base + 20)[0]
    codec, channels = data[info], data[info + 2]
    rate = struct.unpack_from('>H', data, info + 4)[0]
    total, data_at, blocks, block_size, block_samples, _last_size, last_samples, last_padded = \
        struct.unpack_from('>8I', data, info + 12)
    if codec != 2:
        raise ValueError('a BRSTM of codec %d, not DSP-ADPCM' % codec)
    out = []
    for c in range(channels):
        channel = base + struct.unpack_from('>I', data, channels_at + 4 + c * 8 + 4)[0]
        adpcm = base + struct.unpack_from('>I', data, channel + 4)[0]
        coefficients = struct.unpack_from('>16h', data, adpcm)
        h1, h2 = struct.unpack_from('>hh', data, adpcm + 0x24)
        samples = []
        for b in range(blocks):
            last = b == blocks - 1
            # the channels' blocks take turns; the last block of each is its padded size
            at = data_at + b * block_size * channels + c * (last_padded if last else block_size)
            count = last_samples if last else block_samples
            n = 0
            while n < count:
                header = data[at]
                scale, predictor = 1 << (header & 15), (header >> 4) & 7
                c1, c2 = coefficients[predictor * 2], coefficients[predictor * 2 + 1]
                for k in range(min(14, count - n)):
                    byte = data[at + 1 + (k >> 1)]
                    nibble = byte & 15 if k & 1 else byte >> 4
                    if nibble >= 8:
                        nibble -= 16
                    value = (nibble * scale * 2048 + c1 * h1 + c2 * h2 + 1024) >> 11
                    value = -32768 if value < -32768 else 32767 if value > 32767 else value
                    h2, h1 = h1, value
                    samples.append(value)
                n += 14
                at += 8
        out.append(samples[:total])
    return out, rate


def wav(samples, rate):
    body = struct.pack('<%dh' % len(samples), *samples)
    return (b'RIFF' + struct.pack('<I', 36 + len(body)) + b'WAVEfmt ' +
            struct.pack('<IHHIIHH', 16, 1, 1, rate, rate * 2, 2, 16) + b'data' + struct.pack('<I', len(body)) + body)


def cry_wav(data):
    """A stream as a mono WAV, without the silence after it. Returns the WAV and its length in seconds."""
    channels, rate = decode(data)
    mono = [sum(each) // len(each) for each in zip(*channels)]
    last = max((i for i, v in enumerate(mono) if abs(v) > QUIET), default=-1)
    mono = mono[:min(len(mono), last + 1 + TAIL)]
    return wav(mono, rate), len(mono) / rate
