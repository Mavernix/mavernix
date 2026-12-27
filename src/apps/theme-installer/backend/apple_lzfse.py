"""Pure-Python decoder for Apple compressed streams (bvx-, bvxn/LZVN, bvx1/bvx2 LZFSE).

Used by carfile.py to decode CoreUI renditions in macOS 10.12-10.14 .car
asset catalogues without requiring external C libraries.
"""

# A port of Apple's reference LZFSE and LZVN decoders
# (https://github.com/lzfse/lzfse), whose license follows. This file keeps
# it as well as the project's own.
#
# Copyright (c) 2015-2016, Apple Inc. All rights reserved.
#
# Redistribution and use in source and binary forms, with or without modification,
# are permitted provided that the following conditions are met:
#
# 1.  Redistributions of source code must retain the above copyright notice,
#     this list of conditions and the following disclaimer.
#
# 2.  Redistributions in binary form must reproduce the above copyright notice,
#     this list of conditions and the following disclaimer in the documentation
#     and/or other materials provided with the distribution.
#
# 3.  Neither the name of the copyright holder(s) nor the names of any contributors
#     may be used to endorse or promote products derived from this software without
#     specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY
# EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
# OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT
# SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
# INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED
# TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
# BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
# CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
# IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY
# OF SUCH DAMAGE.

import struct

BVX_EOS = b"bvx$"
BVX_RAW = b"bvx-"
BVX_LZVN = b"bvxn"
BVX1 = b"bvx1"
BVX2 = b"bvx2"

# LZFSE base and extra-bits tables from Apple's reference implementation.
L_EXTRA_BITS = (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 3, 5, 8)
L_BASE_VALUE = (0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 20, 28, 60)

M_EXTRA_BITS = (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 5, 8, 11)
M_BASE_VALUE = (0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 24, 56, 312)

D_EXTRA_BITS = (
    0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3,
    4, 4, 4, 4, 5, 5, 5, 5, 6, 6, 6, 6, 7, 7, 7, 7,
    8, 8, 8, 8, 9, 9, 9, 9, 10, 10, 10, 10, 11, 11, 11, 11,
    12, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 14, 15, 15, 15, 15,
)
D_BASE_VALUE = (
    0, 1, 2, 3, 4, 6, 8, 10, 12, 16, 20, 24, 28, 36, 44, 52,
    60, 76, 92, 108, 124, 156, 188, 220, 252, 316, 380, 444, 508, 636, 764, 892,
    1020, 1276, 1532, 1788, 2044, 2556, 3068, 3580, 4092, 5116, 6140, 7164, 8188, 10236, 12284, 14332,
    16380, 20476, 24572, 28668, 32764, 40956, 49148, 57340, 65532, 81916, 98300, 114684, 131068, 163836, 196604, 229372,
)

# Frequency table VLC lookup from Apple's lzfse_fse.c.
FREQ_NBITS = (
    2, 3, 2, 5, 2, 3, 2, 8, 2, 3, 2, 5, 2, 3, 2, 14,
    2, 3, 2, 5, 2, 3, 2, 8, 2, 3, 2, 5, 2, 3, 2, 14,
)
FREQ_VAL = (
    0, 2, 1, 4, 0, 3, 1, -1, 0, 2, 1, 5, 0, 3, 1, -1,
    0, 2, 1, 6, 0, 3, 1, -1, 0, 2, 1, 7, 0, 3, 1, -1,
)


class LzfseError(ValueError):
    """Raised when an Apple compressed payload cannot be decoded."""


def _copy_match(out, dist, m_len):
    if dist <= 0 or dist > len(out):
        raise LzfseError(f"invalid match distance {dist} at output size {len(out)}")
    for _ in range(m_len):
        out.append(out[-dist])


def decode_lzvn(src, out=None, expected_len=None):
    """Decodes raw LZVN compressed bytes, optionally appending into `out`."""
    if out is None:
        out = bytearray()
    start_out = len(out)
    pos = 0
    end = len(src)
    prev_d = 0

    def need(n):
        if pos + n > end:
            raise LzfseError("truncated LZVN stream")

    def copy_literals(n_lit):
        nonlocal pos
        if n_lit:
            need(n_lit)
            out.extend(src[pos:pos + n_lit])
            pos += n_lit

    while pos < end:
        opc = src[pos]
        if opc == 0x06:  # eos
            pos += 1
            break
        if opc == 0x0E:  # nop
            pos += 1
            continue
        if opc == 0xE0:  # lrg_l
            need(2)
            l_lit = src[pos + 1] + 16
            pos += 2
            copy_literals(l_lit)
            continue
        if (opc & 0xF0) == 0xE0:  # sml_l (0xE1..0xEF)
            pos += 1
            copy_literals(opc & 0x0F)
            continue
        if opc == 0xF0:  # lrg_m (large match reusing prev_d)
            need(2)
            m_len = src[pos + 1] + 16
            pos += 2
            _copy_match(out, prev_d, m_len)
            continue
        if (opc & 0xF0) == 0xF0:  # sml_m (0xF1..0xFF, small match reusing prev_d)
            pos += 1
            _copy_match(out, prev_d, opc & 0x0F)
            continue

        if (opc & 0xF0) == 0x70:
            raise LzfseError(f"unknown LZVN opcode 0x{opc:02x}")

        if (opc & 0x07) == 0x06:  # pre_d
            l_lit = (opc >> 6) & 0x03
            m_len = ((opc >> 3) & 0x07) + 3
            pos += 1
            dist = prev_d
        elif (opc & 0xF0) == 0xA0:  # lrg_m / med_d variant?
            # med_d: 101l llmm dddd dddd dddd dddd (3 bytes)
            need(3)
            b0, b1, b2 = src[pos], src[pos + 1], src[pos + 2]
            pos += 3
            l_lit = (b0 >> 3) & 0x03
            m_len = (((b0 & 0x07) << 2) | (b1 & 0x03)) + 3
            dist = (b1 >> 2) | (b2 << 6)
            prev_d = dist
        elif (opc & 0xE0) == 0xA0:  # med_d (0xA0..0xBF)
            need(3)
            b0, b1, b2 = src[pos], src[pos + 1], src[pos + 2]
            pos += 3
            l_lit = (b0 >> 3) & 0x03
            m_len = (((b0 & 0x07) << 2) | (b1 & 0x03)) + 3
            dist = (b1 >> 2) | (b2 << 6)
            prev_d = dist
        elif (opc & 0x07) == 0x07:  # lrg_d
            need(3)
            l_lit = (opc >> 6) & 0x03
            m_len = ((opc >> 3) & 0x07) + 3
            dist = int.from_bytes(src[pos + 1:pos + 3], "little")
            pos += 3
            prev_d = dist
        else:  # sml_d
            need(2)
            l_lit = (opc >> 6) & 0x03
            m_len = ((opc >> 3) & 0x07) + 3
            dist = ((opc & 0x07) << 8) | src[pos + 1]
            pos += 2
            prev_d = dist

        copy_literals(l_lit)
        _copy_match(out, dist, m_len)
        if expected_len is not None and len(out) - start_out >= expected_len:
            break

    return bytes(out)


class _BackBitReader:
    """Reads bits backwards from the end of a padded FSE bitstream."""

    def __init__(self, buf, nbytes, bit_offset):
        # Match Apple's lzfse_fse.h in_flush / in_pull on 64-bit accumulator.
        self.buf = buf
        self.idx = nbytes
        if bit_offset == 0:
            self.idx -= 8
            self.accum = int.from_bytes(buf[self.idx:self.idx + 8], "little") if self.idx >= 0 else 0
            self.accum_nbits = 64
        else:
            self.idx -= 8
            raw = int.from_bytes(buf[max(0, self.idx):self.idx + 8], "little")
            self.accum = raw & ((1 << (64 + bit_offset)) - 1) if bit_offset < 0 else raw
            self.accum_nbits = 64 + bit_offset

    def flush(self):
        nbits = (63 - self.accum_nbits) & -8
        if nbits > 0 and self.idx > 0:
            nbytes = min(nbits >> 3, self.idx)
            self.idx -= nbytes
            chunk = int.from_bytes(self.buf[self.idx:self.idx + nbytes], "little")
            self.accum = (self.accum << (nbytes * 8)) | chunk
            self.accum_nbits += nbytes * 8

    def pull(self, n):
        if n == 0:
            return 0
        self.accum_nbits -= n
        if self.accum_nbits < 0:
            # Implicit zero bits past byte 0 on short (<8 byte) tail streams.
            val = (self.accum << (-self.accum_nbits)) & ((1 << n) - 1)
            self.accum_nbits = 0
            return val
        val = (self.accum >> self.accum_nbits) & ((1 << n) - 1)
        return val


def _init_fse_decoder_table(freqs, nstates):
    """Builds value-symbol FSE table: (k_bits, symbol, delta) per state."""
    table = []
    # Exact Apple fse_init_decoder_table partition of [0, nstates).
    log2_states = nstates.bit_length() - 1
    for sym, freq in enumerate(freqs):
        if freq == 0:
            continue
        k = log2_states - (freq.bit_length() - 1)
        j0 = ((2 * nstates) >> k) - freq
        for j in range(freq):
            if j < j0:
                table.append((k, sym, ((freq + j) << k) - nstates))
            else:
                table.append((k - 1, sym, ((freq + j) << (k - 1)) - nstates))
    if len(table) != nstates:
        raise LzfseError(f"FSE table size {len(table)} != expected {nstates}")
    return table


def _init_lmd_fse_table(freqs, nstates, extra_bits, base_vals):
    """Builds L/M/D value FSE table returning (k_bits, v_bits, v_base, delta)."""
    raw = _init_fse_decoder_table(freqs, nstates)
    out = []
    for k, sym, delta in raw:
        vb = extra_bits[sym] if sym < len(extra_bits) else 0
        base = base_vals[sym] if sym < len(base_vals) else 0
        out.append((k, vb, base, delta))
    return out


def _decode_v1_freq_table(src, offset, n_syms):
    """Decodes packed v2 FSE frequency table starting at offset."""
    freqs = [0] * n_syms
    accum = 0
    nbits = 0
    pos = offset
    end = len(src)
    for i in range(n_syms):
        while nbits < 14 and pos < end:
            accum |= src[pos] << nbits
            nbits += 8
            pos += 1
        lookup = accum & 31
        b = FREQ_NBITS[lookup]
        if b == 8:
            val = ((accum >> 4) & 0x0F) + 8
        elif b == 14:
            val = ((accum >> 4) & 0x3FF) + 24
        else:
            val = FREQ_VAL[lookup]
        accum >>= b
        nbits -= b
        freqs[i] = val
    # Advance pos to byte boundary after unused bits.
    unused_bytes = nbits // 8
    return freqs, pos - unused_bytes


def _decode_lzfse_v1(header_bytes, body):
    """Decodes an unpacked bvx1 header + FSE streams."""
    # bvx1 header matches lzfse_compressed_block_header_v1 (770 bytes after 4-byte magic).
    (
        n_raw, n_lit_raw, n_lit_payload, n_matches, n_lmd_payload,
        lit_bits, l_state, m_state, d_state,
        lmd_bits,
    ) = struct.unpack_from("<5Ii3Hi", header_bytes, 0)
    # States follow in header_bytes at offset 36: 4 uint16 lit_state, then uint16 tables.
    lit_states = list(struct.unpack_from("<4H", header_bytes, 34))
    # Offsets 42..: l_freq(20*2), m_freq(20*2), d_freq(64*2), lit_freq(256*2)
    l_freq = struct.unpack_from("<20H", header_bytes, 42)
    m_freq = struct.unpack_from("<20H", header_bytes, 82)
    d_freq = struct.unpack_from("<64H", header_bytes, 122)
    lit_freq = struct.unpack_from("<256H", header_bytes, 250)

    lit_tbl = _init_fse_decoder_table(lit_freq, 1024)
    lit_stream = body[:n_lit_payload]
    literals = bytearray(n_lit_raw)
    if n_lit_raw:
        br = _BackBitReader(lit_stream, n_lit_payload, lit_bits)
        s0, s1, s2, s3 = lit_states
        for i in range(0, n_lit_raw, 4):
            br.flush()
            k, sym, dlt = lit_tbl[s0]; s0 = dlt + br.pull(k); literals[i] = sym
            k, sym, dlt = lit_tbl[s1]; s1 = dlt + br.pull(k); literals[i + 1] = sym
            k, sym, dlt = lit_tbl[s2]; s2 = dlt + br.pull(k); literals[i + 2] = sym
            k, sym, dlt = lit_tbl[s3]; s3 = dlt + br.pull(k); literals[i + 3] = sym

    l_tbl = _init_lmd_fse_table(l_freq, 64, L_EXTRA_BITS, L_BASE_VALUE)
    m_tbl = _init_lmd_fse_table(m_freq, 64, M_EXTRA_BITS, M_BASE_VALUE)
    d_tbl = _init_lmd_fse_table(d_freq, 256, D_EXTRA_BITS, D_BASE_VALUE)

    lmd_stream = body[n_lit_payload:n_lit_payload + n_lmd_payload]
    out = bytearray()
    lit_idx = 0
    prev_d = 0
    if n_matches:
        br = _BackBitReader(lmd_stream, n_lmd_payload, lmd_bits)
        for _ in range(n_matches):
            br.flush()
            k, vb, base, dlt = l_tbl[l_state]; l_state = dlt + br.pull(k)
            l_val = base + br.pull(vb)
            k, vb, base, dlt = m_tbl[m_state]; m_state = dlt + br.pull(k)
            m_val = base + br.pull(vb)
            k, vb, base, dlt = d_tbl[d_state]; d_state = dlt + br.pull(k)
            d_val = base + br.pull(vb)
            if d_val == 0:
                d_val = prev_d
            prev_d = d_val
            if l_val:
                out.extend(literals[lit_idx:lit_idx + l_val])
                lit_idx += l_val
            if m_val:
                _copy_match(out, d_val, m_val)
    if len(out) != n_raw:
        raise LzfseError(f"LZFSE decoded {len(out)} bytes, expected {n_raw}")
    return bytes(out)


def _decode_lzfse_v2(stream, offset):
    """Unpacks bvx2 packed header into v1 header layout and decodes block."""
    # lzfse_compressed_block_header_v2 fixed prefix is 28 bytes after 4-byte magic:
    # n_raw_bytes(u32), packed_fields(u64 x 3), n_bytes(u32)?
    n_raw, f0, f1, f2 = struct.unpack_from("<I3Q", stream, offset)
    header_size = (f2 >> 0) & 0xFFFFFFFF  # wait: Apple v2 packed header layout
    # Exact bitfields from lzfse_internal.h:
    # packed_fields[0]: n_literals(20) | n_literal_payload_bytes(20) | n_matches(20) | literal_bits(3)+sign
    # packed_fields[1]: literal_state[0..3](10*4=40) | n_lmd_payload_bytes(20) | lmd_bits(3)+sign
    # packed_fields[2]: header_size(32) | l_state(10) | m_state(10) | d_state(10)
    def sbits(val, pos, width):
        v = (val >> pos) & ((1 << width) - 1)
        if v & (1 << (width - 1)):
            v -= 1 << width
        return v

    n_lit_raw = f0 & 0xFFFFF
    n_lit_payload = (f0 >> 20) & 0xFFFFF
    n_matches = (f0 >> 40) & 0xFFFFF
    lit_bits = ((f0 >> 60) & 0x7) - 7

    lit_states = [(f1 >> (10 * i)) & 0x3FF for i in range(4)]
    n_lmd_payload = (f1 >> 40) & 0xFFFFF
    lmd_bits = ((f1 >> 60) & 0x7) - 7

    header_size = f2 & 0xFFFFFFFF
    l_state = (f2 >> 32) & 0x3FF
    m_state = (f2 >> 42) & 0x3FF
    d_state = (f2 >> 52) & 0x3FF

    freq_off = offset + 28
    freq_end = offset - 4 + header_size  # header_size includes 4-byte magic
    all_freqs = [0] * (20 + 20 + 64 + 256)
    if freq_off < freq_end:
        decoded_freqs, _ = _decode_v1_freq_table(stream[:freq_end], freq_off, len(all_freqs))
        all_freqs = decoded_freqs
    l_freq = all_freqs[0:20]
    m_freq = all_freqs[20:40]
    d_freq = all_freqs[40:104]
    lit_freq = all_freqs[104:360]

    v1_header = struct.pack(
        "<5Ii3Hi4H20H20H64H256H",
        n_raw, n_lit_raw, n_lit_payload, n_matches, n_lmd_payload,
        lit_bits, l_state, m_state, d_state, lmd_bits,
        *lit_states, *l_freq, *m_freq, *d_freq, *lit_freq,
    )
    body = stream[freq_end:freq_end + n_lit_payload + n_lmd_payload]
    return _decode_lzfse_v1(v1_header, body), freq_end + n_lit_payload + n_lmd_payload


def decode(data):
    """Decompresses an Apple bvx container stream (bvx-, bvxn, bvx1, bvx2)."""
    pos = 0
    end = len(data)
    out = bytearray()
    while pos + 4 <= end:
        magic = data[pos:pos + 4]
        if magic == BVX_EOS:
            break
        pos += 4
        if magic == BVX_RAW:
            (n_raw,) = struct.unpack_from("<I", data, pos)
            pos += 4
            out.extend(data[pos:pos + n_raw])
            pos += n_raw
        elif magic == BVX_LZVN:
            n_raw, n_comp = struct.unpack_from("<II", data, pos)
            pos += 8
            out.extend(decode_lzvn(data[pos:pos + n_comp], expected_len=n_raw))
            pos += n_comp
        elif magic == BVX1:
            hdr_len = 766
            hdr = data[pos:pos + hdr_len]
            n_lit_payload, _n_matches, n_lmd_payload = struct.unpack_from("<III", hdr, 8)
            body = data[pos + hdr_len:pos + hdr_len + n_lit_payload + n_lmd_payload]
            out.extend(_decode_lzfse_v1(hdr, body))
            pos += hdr_len + n_lit_payload + n_lmd_payload
        elif magic == BVX2:
            block, next_pos = _decode_lzfse_v2(data, pos)
            out.extend(block)
            pos = next_pos
        else:
            raise LzfseError(f"unknown bvx magic {magic!r} at offset {pos - 4}")
    return bytes(out)
