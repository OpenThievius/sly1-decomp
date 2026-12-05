// SPDX-License-Identifier: CC0-1.0
// PAL reads the conversion letter as an unsigned byte (lbu where US has lb)
s32 ExtractIntegerSign(FormatSpec* self, void* dst);
s32 GetConversionRadix(u8 c);

// Writes one integer conversion into the sink, honouring the spec: sign (d, i), the alternate
// prefix (0b, 0, 0x), precision as minimum digits, width with left, zero or space padding, upper
// case, and the case of a zero value with an explicit precision of zero printing nothing.
void FormatIntegerArg(FormatSpec* self, OutputBuffer* sink, u64 value)
{
    char buf[0x50];
    char pfx[0x10];
    char padc[0x10];
    IntegerArg val;
    s32 total;
    s32 lead;
    s32 trail;
    s32 zeros;
    s32 plen;
    s32 ndig;
    s32 n;

    val.v = value;
    // A precision turns zero padding off; a zero with an explicit precision of 0 prints no digits
    if (self->noprec != 0 || self->prec != 0) {
        self->zero = 0;
    }
    if (self->noprec != 0 && val.v == 0) {
        plen = 0;
        zeros = 0;
        ndig = 0;
    } else {
        // The sign or the alternate prefix, then the digits; zeros make up the precision
        s32 neg = ExtractIntegerSign(self, &val);
        zeros = self->prec;
        pfx[0] = 0;
        switch ((u8)self->conv) {
        case 'd':
        case 'i':
            if (neg) {
                __builtin_strcpy(pfx, "-");
            } else if (self->plus) {
                __builtin_strcpy(pfx, "+");
            } else if (self->space) {
                __builtin_strcpy(pfx, " ");
            }
            zeros -= GetStringLength(pfx);
            break;
        case 'b':
            if (self->alt) {
                __builtin_strcpy(pfx, "0b");
            }
            break;
        case 'o':
            if (self->alt) {
                __builtin_strcpy(pfx, "0");
            }
            break;
        case 'x':
            if (self->alt) {
                __builtin_strcpy(pfx, "0x");
            }
            break;
        }
        plen = GetStringLength(pfx);
        ndig = WriteIntegerDigits((u8*)buf, 0x40, val.v, GetConversionRadix(self->conv));
        zeros -= ndig;
        zeros = zeros >= 0 ? zeros : 0;
    }
    buf[ndig] = 0;
    if (self->upper) {
        UppercaseString(pfx);
        UppercaseString(buf);
    }
    // Pad to the width: spaces before or after, or zeros between the prefix and the digits
    total = plen + zeros + ndig;
    lead = 0;
    trail = 0;
    if (total < self->width) {
        s32 rem = self->width - total;
        if (self->left) {
            trail = rem;
        } else if (self->zero == 0) {
            lead = rem;
        } else if (ndig != 0) {
            zeros += rem;
        } else {
            lead = rem;
        }
    }
    // Spaces, prefix, zeros, digits, spaces
    padc[0] = ' ';
    n = lead;
    while (n-- > 0) {
        if (AppendToOutputBuffer(sink, padc, 1) != 1) {
            break;
        }
    }
    AppendToOutputBuffer(sink, pfx, plen);
    padc[0] = '0';
    n = zeros;
    while (n-- > 0) {
        if (AppendToOutputBuffer(sink, padc, 1) != 1) {
            break;
        }
    }
    AppendToOutputBuffer(sink, buf, ndig);
    padc[0] = ' ';
    n = trail;
    while (n-- > 0) {
        if (AppendToOutputBuffer(sink, padc, 1) != 1) {
            break;
        }
    }
}
