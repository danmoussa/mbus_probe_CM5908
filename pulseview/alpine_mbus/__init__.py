##
## Alpine / BMW M-Bus CD-changer protocol decoder for sigrok / PulseView.
##
## This program is free software; you can redistribute it and/or modify
## it under the terms of the GNU General Public License as published by
## the Free Software Foundation; either version 2 of the License, or
## (at your option) any later version.
##

'''
Alpine M-Bus is the single-wire CD-changer bus used by 1990s Alpine head units
and Alpine-built OEM radios (e.g. the BMW E30 CM5908).

The line idles high (~10 V) and is pulled low by open-collector outputs.
Each bit starts with a low pulse: ~0.6 ms = 0, ~1.8 ms = 1, bit period ~3 ms.
Packets are hex nibbles, MSB first. The first nibble is the address
(1 = head unit, 9 = changer); the last nibble is a checksum:
XOR of all other nibbles, plus 1, wrapped to 4 bits.

By default the decoder expects the inverted signal from the probe board's
receive transistor (Q1 collector / ESP32 GPIO27). Set "Line polarity" to
"normal" when probing a divided-down copy of the bus itself.
'''

from .pd import Decoder
