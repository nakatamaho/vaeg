# Copyright (c) 2026 Nakata Maho
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR "AS IS" AND ANY EXPRESS OR
# IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
# WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
# DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
# INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
# (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
# SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
# HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
# STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
# IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
# POSSIBILITY OF SUCH DAMAGE.
"""Host reference for conditional WAITPRB IRQ calculations, not authorization to arm an IRQ."""

from dataclasses import dataclass
from fractions import Fraction
from struct import unpack_from


def check(condition, reason):
    if not condition:
        raise ValueError('WPRB_IRQ_' + reason)


def threshold(nmax, observe):
    """Caller supplies an independently bounded nmax and a fresh edge per call."""
    check(1 <= nmax <= 2046, 'RANGE')
    low, high = 0, nmax
    if observe(low) or not observe(high):
        raise ValueError('WPRB_IRQ_OUT_OF_RANGE')
    while high-low > 1:
        mid = (low+high)//2
        if observe(mid):
            high = mid
        else:
            low = mid
    check(not observe(low) and observe(high), 'NON_MONOTONE')
    return high


def replay_single(rec, offset, nmax, profile, resume):
    """Independently replay a complete SET and its four arms, never fill missing points."""
    check(512 <= offset <= len(rec)-64, 'SET_OFFSET')
    header = rec[offset:offset+64]
    ticks = {1: 32, 2: 16, 3: 8, 4: 16}
    check(profile in ticks and header[0] == 5 and header[2] == 3 and header[5] == profile
          and header[3] in (1, 2) and 1 <= header[4] <= 7 and header[6:8] == b'\x01\x01', 'SET')
    check(unpack_from('<I', header, 8)[0] == 0, 'SET_REASON')
    cursor = offset+64
    result = []
    for arm in range(4):
        count, state, start, errors, minimum, found, reserved = unpack_from('<BBHIHBB', header, 16+12*arm)
        check(4 <= count <= 15 and start == cursor and state == found == 1 and not errors and not reserved,
              'ARM')
        end = start + count*32
        check(end <= min(len(rec), 6142), 'TRUNCATED')

        def observe(n):
            nonlocal cursor
            check(cursor < end, 'MISSING_POINT')
            point = rec[cursor:cursor+32]
            cursor += 32
            check(point[:8] == bytes([3, header[1], arm, header[3], header[4], 1, 0, 0]), 'RUN')
            steps, tick, status, b, pc, sync = unpack_from('<HHBBHI', point, 16)
            check((steps, tick) == (n, ticks[profile] * (2 if arm == 1 else 1)), 'POINT')
            check(sync and point[12:14] == b'\x20\x20' and not status & 0x80, 'PHASE')
            check(b == int(arm >= 2) and (not b or pc == resume), 'ACCEPT')
            return status & 1

        result.append(threshold(nmax, observe))
        check(cursor == end and minimum == result[-1], 'THRESHOLD')
    return result, cursor


@dataclass(frozen=True)
class Interval:
    center: Fraction
    radius: Fraction

    def __post_init__(self):
        check(self.radius >= 0, 'BOUND')

    def scaled(self, factor):
        return Interval(self.center*factor, self.radius*abs(factor))

    def minus(self, other):
        return Interval(self.center-other.center, self.radius+other.radius)


def cumulative(window, work, accepted, residual):
    """Microseconds. Window excludes fixed edge/entry/exit costs. No implicit zero error.

    residual[0:2] bound integrated poll residuals of C and C32. The last
    two bound *all* non-t terms of Ui, including both arms' residuals.
    No cancellation assumed for dependent intervals, no sqrt(K) scaling.
    """
    check(len(work) == len(accepted) == len(residual) == 4, 'ARMS')
    check(all(0 < n <= 0xffffffff for n in work) and min(residual) >= 0, 'BOUND')
    check(tuple(accepted[:2]) == (0, 0) and all(2000 <= k <= 65535 for k in accepted[2:]), 'COUNT')
    t, t32 = (Interval(window.center, window.radius+residual[i]).scaled(Fraction(1, work[i]))
              for i in (0, 1))
    l32 = t32.minus(t)
    lost = []
    for i in (2, 3):
        time = t.scaled(work[0]-work[i])
        lost.append(Interval(time.center, time.radius+residual[i]).scaled(Fraction(1, accepted[i])))
    d0, d32 = lost
    e32 = d32.minus(d0)
    check(all(x.center > x.radius for x in (t, t32, l32, d0, d32, e32)), 'CALIBRATION')
    check(all(x.radius*10 <= x.center for x in (l32, d0, d32, e32)), 'PRECISION')
    check(abs(l32.center-e32.center) <= l32.radius+e32.radius, 'EXTENSION_MISMATCH')
    return t, t32, l32, d0, d32, e32
