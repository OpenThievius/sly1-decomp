// SPDX-License-Identifier: CC0-1.0
// PAL reads the conversion letter as an unsigned byte (lbu where US has lb)
s32 ExtractIntegerSign(FormatSpec* self, void* dst);
s32 GetConversionRadix(u8 c);

// Writes one integer conversion into the sink, honouring the spec: sign (d, i), the alternate
// prefix (0b, 0, 0x), precision as minimum digits, width with left, zero or space padding, upper
// case, and the case of a zero value with an explicit precision of zero printing nothing.
void FormatIntegerArg(FormatSpec* spec, OutputBuffer* sink, u64 value)
{
    char digits[0x50];
    char prefix[0x10];
    char padScratch[0x10];
    u64 magnitude;
    s32 total;
    s32 leading;
    s32 trailing;
    s32 zeros;
    s32 prefixLength;
    s32 digitCount;

    magnitude = value;
    // A precision turns zero padding off; a zero with an explicit precision of 0 prints no digits
    if (spec->noprec != 0 || spec->prec != 0) {
        spec->zero = 0;
    }
    if (spec->noprec != 0 && magnitude == 0) {
        prefixLength = 0;
        zeros = 0;
        digitCount = 0;
    } else {
        // The sign or the alternate prefix, then the digits; zeros make up the precision
        s32 negative = ExtractIntegerSign(spec, &magnitude);
        zeros = spec->prec;
        prefix[0] = 0;
        switch ((u8)spec->conv) {
        case 'd':
        case 'i':
            if (negative) {
                __builtin_strcpy(prefix, "-");
            } else if (spec->plus) {
                __builtin_strcpy(prefix, "+");
            } else if (spec->space) {
                __builtin_strcpy(prefix, " ");
            }
            zeros -= GetStringLength(prefix);
            break;
        case 'b':
            if (spec->alt) {
                __builtin_strcpy(prefix, "0b");
            }
            break;
        case 'o':
            if (spec->alt) {
                __builtin_strcpy(prefix, "0");
            }
            break;
        case 'x':
            if (spec->alt) {
                __builtin_strcpy(prefix, "0x");
            }
            break;
        }
        prefixLength = GetStringLength(prefix);
        // At most 64 digits, a u64 in binary
        digitCount = WriteIntegerDigits((u8*)digits, 64, magnitude, GetConversionRadix(spec->conv));
        zeros -= digitCount;
        zeros = zeros >= 0 ? zeros : 0;
    }
    digits[digitCount] = 0;
    if (spec->upper) {
        UppercaseString(prefix);
        UppercaseString(digits);
    }
    // Pad to the width: spaces before or after, or zeros between the prefix and the digits
    total = prefixLength + zeros + digitCount;
    leading = 0;
    trailing = 0;
    if (total < spec->width) {
        s32 padding = spec->width - total;
        if (spec->left) {
            trailing = padding;
        } else if (spec->zero == 0) {
            leading = padding;
        } else if (digitCount != 0) {
            zeros += padding;
        } else {
            leading = padding;
        }
    }
    // Spaces, prefix, zeros, digits, spaces
    AppendRepeated(sink, padScratch, ' ', leading);
    AppendToOutputBuffer(sink, prefix, prefixLength);
    AppendRepeated(sink, padScratch, '0', zeros);
    AppendToOutputBuffer(sink, digits, digitCount);
    AppendRepeated(sink, padScratch, ' ', trailing);
}
