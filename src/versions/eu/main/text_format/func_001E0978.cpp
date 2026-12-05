// SPDX-License-Identifier: CC0-1.0
// PAL reads the format string as unsigned bytes (lbu where US has lb)
s32 ParseSignedDecimal(u8* s, s32* out);

// Parses the format conversion starting at the '%' into spec and returns how many characters it
// used. A small state machine reads the flags (- + space # 0), width and precision (a number or *
// from the arguments), the length modifier (including vector and matrix counts) and the conversion
// letter, whose upper case sets the upper flag.
s32 ParseFormatSpec(u8* at, FormatSpec* spec, s32** va)
{
    s32 state = FORMAT_PARSE_PERCENT;
    u8* p = at;
    s32 next;

    FillMemory(spec, 0, sizeof(FormatSpec));
    if (*at != 0) {
        for (;;) {
            s32 advance = 0;
            next = state;
            switch (state) {
            // The '%' (a "%%" is complete at once)
            case FORMAT_PARSE_PERCENT: {
                u8 percent = *p;
                if (percent != '%') {
                    next = FORMAT_PARSE_DONE;
                } else {
                    u8 following = p[1];
                    next = FORMAT_PARSE_FLAGS;
                    if (following == percent) {
                        spec->conv = following;
                        next = FORMAT_PARSE_DONE;
                        advance = 2;
                    } else {
                        advance = 1;
                    }
                }
                break;
            }
            // The flags: - + space # 0
            case FORMAT_PARSE_FLAGS:
                switch (*p) {
                case '-':
                    spec->left = 1;
                    advance = 1;
                    break;
                case '+':
                    spec->plus = 1;
                    advance = 1;
                    break;
                case ' ':
                    spec->space = 1;
                    advance = 1;
                    break;
                case '#':
                    spec->alt = 1;
                    advance = 1;
                    break;
                case '0':
                    spec->zero = 1;
                    advance = 1;
                    break;
                default:
                    next = FORMAT_PARSE_WIDTH;
                    break;
                }
                break;
            // The width (a number, or '*' from the arguments, negative meaning left-aligned),
            // and a '.' that announces a precision
            case FORMAT_PARSE_WIDTH:
                if (*p == '*') {
                    s32 width = TakeIntArg(va);
                    spec->width = width;
                    if (width < 0) {
                        // Retail takes the absolute value here; a plain -width compiles differently
                        width = (width < 0) ? -width : width;
                        spec->left = 1;
                        spec->width = width;
                    }
                    advance = 1;
                } else {
                    advance = ParseSignedDecimal(p, &spec->width);
                }
                if (p[advance] == '.') {
                    next = FORMAT_PARSE_PRECISION;
                    advance++;
                } else {
                    next = FORMAT_PARSE_LENGTH;
                }
                break;
            // The precision; an explicit 0 is remembered as noprec
            case FORMAT_PARSE_PRECISION:
                if (*p == '*') {
                    s32 precision = TakeIntArg(va);
                    advance = 1;
                    spec->prec = (precision < 0) ? -precision : precision;
                } else {
                    advance = ParseSignedDecimal(p, &spec->prec);
                }
                spec->noprec = spec->prec == 0;
                next = FORMAT_PARSE_LENGTH;
                break;
            // The length: h is 16 bits, l, ll, L and q are 64; v and V a vector of 3 or 4 floats,
            // m and M a 3 by 3 or 4 by 4 matrix
            case FORMAT_PARSE_LENGTH: {
                switch (*p) {
                case 'h':
                    spec->length = FORMAT_LENGTH_SHORT;
                    advance = 1;
                    break;
                case 'l':
                    advance = 1;
                    if (p[1] != 'l') {
                        spec->length = FORMAT_LENGTH_LONG;
                        break;
                    }
                    // "ll": fall through to take the second 'l' too
                case 'L':
                case 'q':
                    spec->length = FORMAT_LENGTH_LONG;
                    advance++;
                    break;
                case 'M':
                case 'V':
                case 'm':
                case 'v': {
                    // Upper case is the 4-wide form; a vector is a matrix of one row
                    s32 count = 3;
                    s32 rows = 1;
                    if (IsUpperChar(*p)) {
                        count = 4;
                    }
                    spec->vectorCount = count;
                    if (ToLowerChar(*p) != 'v') {
                        rows = count;
                    }
                    spec->matrixRows = rows;
                    advance = 1;
                    break;
                }
                default:
                    break;
                }
                next = FORMAT_PARSE_CONVERSION;
                break;
            }
            // The conversion letter, lower-cased, an upper-case one setting the upper flag
            case FORMAT_PARSE_CONVERSION:
                if (*p != '%') {
                    spec->upper = IsUpperChar(*p);
                    spec->conv = ToLowerChar(*p);
                }
                advance = 1;
                next = FORMAT_PARSE_DONE;
                break;
            default:
                return p - at;
            }
            p += advance;
            state = next;
            if (*p == 0 || next == FORMAT_PARSE_DONE) {
                break;
            }
        }
    }
    return p - at;
}
