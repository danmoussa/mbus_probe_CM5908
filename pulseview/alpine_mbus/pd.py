##
## Alpine / BMW M-Bus CD-changer protocol decoder for sigrok / PulseView.
## Licensed GPL-2.0-or-later (same as libsigrokdecode decoders).
##

import sigrokdecode as srd


class SamplerateError(Exception):
    pass


# Annotation indices
ANN_BIT, ANN_NIBBLE, ANN_PACKET, ANN_ERROR = range(4)

KNOWN_COMMANDS = {
    '18A': 'ping',
    '982': 'ping OK',
}


def checksum(nibbles):
    x = 0
    for n in nibbles:
        x ^= n
    return (x + 1) & 0x0F


class Decoder(srd.Decoder):
    api_version = 3
    id = 'alpine_mbus'
    name = 'Alpine M-Bus'
    longname = 'Alpine / BMW M-Bus CD changer bus'
    desc = 'Single-wire pulse-width CD changer bus (Alpine, BMW CM5908).'
    license = 'gplv2+'
    inputs = ['logic']
    outputs = []
    tags = ['Automotive']
    channels = (
        {'id': 'bus', 'name': 'BUS', 'desc': 'M-Bus line or Q1 collector'},
    )
    options = (
        {'id': 'polarity', 'desc': 'Line polarity',
         'default': 'inverted', 'values': ('inverted', 'normal')},
        {'id': 'threshold_us', 'desc': '0/1 threshold (us)', 'default': 1200},
        {'id': 'min_us', 'desc': 'Shortest valid pulse (us)', 'default': 200},
        {'id': 'max_us', 'desc': 'Longest valid pulse (us)', 'default': 3500},
        {'id': 'end_us', 'desc': 'Idle time that ends a packet (us)', 'default': 4000},
    )
    annotations = (
        ('bit', 'Bit'),
        ('nibble', 'Nibble'),
        ('packet', 'Packet'),
        ('error', 'Error'),
    )
    annotation_rows = (
        ('bits', 'Bits', (ANN_BIT,)),
        ('nibbles', 'Nibbles', (ANN_NIBBLE,)),
        ('packets', 'Packets', (ANN_PACKET, ANN_ERROR)),
    )

    def __init__(self):
        self.reset()

    def reset(self):
        self.samplerate = None
        self.bits = []

    def metadata(self, key, value):
        if key == srd.SRD_CONF_SAMPLERATE:
            self.samplerate = value

    def start(self):
        self.out_ann = self.register(srd.OUTPUT_ANN)

    def us_to_samples(self, us):
        return max(1, int(us * self.samplerate / 1e6))

    def samples_to_us(self, n):
        return n * 1e6 / self.samplerate

    def emit_packet(self):
        bits = self.bits
        self.bits = []
        if not bits:
            return
        ss, es = bits[0][0], bits[-1][1]
        if len(bits) % 4 != 0:
            raw = ''.join(str(b[2]) for b in bits)
            self.put(ss, es, self.out_ann,
                     [ANN_ERROR, ['%d bits (not a multiple of 4): %s' % (len(bits), raw),
                                  '%d bits?' % len(bits), 'Err']])
            return

        nibbles = []
        for i in range(0, len(bits), 4):
            group = bits[i:i + 4]
            val = 0
            for b in group:
                val = (val << 1) | b[2]
            nibbles.append(val)
            self.put(group[0][0], group[-1][1], self.out_ann,
                     [ANN_NIBBLE, ['%X' % val]])

        hexstr = ''.join('%X' % n for n in nibbles)
        ok = len(nibbles) >= 2 and checksum(nibbles[:-1]) == nibbles[-1]
        who = {1: 'radio', 9: 'changer'}.get(nibbles[0], '?')
        name = KNOWN_COMMANDS.get(hexstr, '')
        label = '%s  %s%s  %s' % (hexstr, who, (' ' + name) if name else '',
                                  'OK' if ok else 'CHECKSUM FAIL')
        self.put(ss, es, self.out_ann,
                 [ANN_PACKET if ok else ANN_ERROR, [label, hexstr]])

    def decode(self):
        if not self.samplerate:
            raise SamplerateError('Cannot decode without samplerate.')

        inverted = self.options['polarity'] == 'inverted'
        start_edge = 'r' if inverted else 'f'    # bus being pulled low
        end_edge = 'f' if inverted else 'r'      # bus released
        idle_level = 'l' if inverted else 'h'

        thr = self.options['threshold_us']
        min_us = self.options['min_us']
        max_us = self.options['max_us']
        end_samples = self.us_to_samples(self.options['end_us'])

        # Start from an idle bus.
        self.wait({0: idle_level})

        while True:
            if self.bits:
                self.wait([{0: start_edge}, {'skip': end_samples}])
                if not self.matched[0]:
                    self.emit_packet()
                    continue
            else:
                self.wait({0: start_edge})

            ss = self.samplenum
            self.wait({0: end_edge})
            es = self.samplenum
            width = self.samples_to_us(es - ss)

            if width < min_us or width > max_us:
                self.put(ss, es, self.out_ann,
                         [ANN_ERROR, ['Glitch %.0f us' % width, 'Glitch', 'G']])
                continue

            value = 1 if width > thr else 0
            self.put(ss, es, self.out_ann,
                     [ANN_BIT, ['%d (%.0f us)' % (value, width), str(value)]])
            self.bits.append((ss, es, value))
