#!/usr/bin/env python3
"""
Offline test for the PulseView decoder in ../pulseview/alpine_mbus.

Builds a fake 'sigrokdecode' module, generates a simulated capture
(radio ping 18A, changer reply 982, plus a corrupted packet and a glitch)
and checks that the decoder reports the right packets.

Run:  python3 tools/test_decoder.py
"""
import os
import sys
import types

# ---------------- minimal sigrokdecode stand-in ----------------
srd = types.ModuleType('sigrokdecode')
srd.OUTPUT_ANN = 0
srd.SRD_CONF_SAMPLERATE = 1


class _Base:
    def register(self, kind):
        return kind

    def put(self, ss, es, out, data):
        self.results.append((ss, es, data[0], data[1][0]))

    def _cond_hit(self, cond, i, start):
        for key, want in cond.items():
            if key == 'skip':
                if i - start < want:
                    return False
                continue
            cur, prev = self._data[i], self._data[i - 1] if i > 0 else self._data[i]
            if want == 'h' and cur != 1: return False
            if want == 'l' and cur != 0: return False
            if want == 'r' and not (prev == 0 and cur == 1): return False
            if want == 'f' and not (prev == 1 and cur == 0): return False
            if want == 'e' and prev == cur: return False
        return True

    def wait(self, conds):
        if isinstance(conds, dict):
            conds = [conds]
        start = self.samplenum
        i = start + 1 if self._started else start
        self._started = True
        while i < len(self._data):
            hits = tuple(self._cond_hit(c, i, start) for c in conds)
            if any(hits):
                self.samplenum = i
                self.matched = hits
                return (self._data[i],)
            i += 1
        raise EOFError


srd.Decoder = _Base
sys.modules['sigrokdecode'] = srd

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'pulseview'))
from alpine_mbus.pd import Decoder  # noqa: E402

# ---------------- simulated capture ----------------
RATE = 1_000_000  # 1 MHz


def packet(hexstr, data):
    """Append an inverted-polarity packet (1 = bus pulled low)."""
    for ch in hexstr:
        v = int(ch, 16)
        for b in range(3, -1, -1):
            one = (v >> b) & 1
            low = 1800 if one else 600
            data += [1] * low + [0] * (3000 - low)


data = [0] * 5000
packet('18A', data)          # radio ping
data += [0] * 10000
packet('982', data)          # changer reply
data += [0] * 10000
packet('181', data)          # bad checksum
data += [0] * 10000
data += [1] * 50 + [0] * 10000   # 50 us glitch
packet('18A', data)
data += [0] * 20000


def run(dec_data, polarity='inverted'):
    d = Decoder()
    d.options = {'polarity': polarity, 'threshold_us': 1200, 'min_us': 200,
                 'max_us': 3500, 'end_us': 4000}
    d.results = []
    d.samplenum = 0
    d._data = dec_data
    d._started = False
    d.matched = ()
    d.metadata(srd.SRD_CONF_SAMPLERATE, RATE)
    d.start()
    try:
        d.decode()
    except EOFError:
        pass
    return d.results


def summary(results):
    return [(kind, text) for _, _, kind, text in results if kind in (2, 3)]


expected = [
    (2, '18A  radio ping  OK'),
    (2, '982  changer ping OK  OK'),
    (3, '181  radio  CHECKSUM FAIL'),
    (3, 'Glitch 50 us'),
    (2, '18A  radio ping  OK'),
]

ok = True
for pol, sig in (('inverted', data), ('normal', [1 - x for x in data])):
    got = summary(run(sig, pol))
    status = 'PASS' if got == expected else 'FAIL'
    ok &= got == expected
    print('%-8s polarity: %s' % (pol, status))
    for g in got:
        print('    ', g[1])

sys.exit(0 if ok else 1)
