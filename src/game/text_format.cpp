// SPDX-License-Identifier: CC0-1.0
// Formatted text (the game's own printf), the string functions, the recursive lock and the render thread.
#include "common.h"
#include "output_buffer.h"
#include "glyph_char.h"
#include "semaphore_params.h"
#include "thread_params.h"
#include "functions/heap.h"
#include "functions/output_buffer.h"
#include "functions/render_frame.h"
#include "functions/math_helpers.h"
#include "functions/char_class_table.h"
#include "functions/logarithm_base10.h"
#include "functions/memory_set.h"
#include "functions/power.h"
#include "functions/text_format.h"
#include "double_bits.h"
#include "char_class.h"
#include "recursive_lock.h"
#include "kernel_calls.h"
#include "link_symbols.h"
#include "varargs.h"
#include "libc.h"

// The file handle of an output buffer that goes to the debug output.
#define OUTPUT_BUFFER_NO_FILE -1

// Returns whether a character is an upper-case letter.
static inline s32 IsUpperChar(s32 ch) { return (g_charClassTable + 1)[ch] & CHAR_CLASS_UPPER; }

// Returns a character in lower case.
static inline s32 ToLowerChar(s32 ch) { return IsUpperChar(ch) ? ch + CHAR_CASE_OFFSET : ch; }

// Turns a string into upper case in place.
#ifdef VERSION_EU
#define UppercaseText(text) UppercaseByteString(text)
#else
#define UppercaseText(text) UppercaseString(text)
#endif

// The parts of a conversion, in the order they are written.
enum FormatParseState {
    FORMAT_PARSE_PERCENT,
    FORMAT_PARSE_FLAGS,
    FORMAT_PARSE_WIDTH,
    FORMAT_PARSE_PRECISION,
    FORMAT_PARSE_LENGTH,
    FORMAT_PARSE_CONVERSION,
    FORMAT_PARSE_DONE
};

// The size of an integer argument.
enum FormatLength {
    FORMAT_LENGTH_INT,
    FORMAT_LENGTH_SHORT,    // h
    FORMAT_LENGTH_LONG      // l, ll, L, q: 64 bits
};

// A conversion of a format string: "%-+ #0width.precision", the argument's size and the letter.
struct FormatSpec {
    s32 leftAlign;          // '-'
    s32 plus;               // '+'
    s32 space;              // ' '
    s32 alternate;          // '#'
    s32 zeroPad;            // '0'
    s32 zeroPrecision;      // the precision was given as 0
    s32 width;
    s32 precision;
    s32 length;             // a FormatLength
    s32 vectorCount;        // the floats of a vector (v 3, V 4) or of a matrix's row, 0 for a lone number
    s32 matrixRows;         // the rows of a matrix (m 3, M 4), 1 for a vector
    u8 conversion;          // the letter, in lower case
    s32 upper;              // the letter was in upper case
};

// Writes a character count times, or until the sink is full.
static inline void PadOutputBuffer(OutputBuffer* sink, u8 ch, s32 count)
{
    u8 buf = ch;
    while (count-- > 0) {
        if (AppendToOutputBuffer(sink, (void*)&buf, 1) != 1) {
            break;
        }
    }
}

#define RENDER_THREAD_STACK_SIZE 0x20000
u8 g_renderThreadStack[RENDER_THREAD_STACK_SIZE] __attribute__((aligned(16)));

s32 ParseFormatSpec(GlyphChar* at, FormatSpec* spec, u8** va);
s32 ParseSignedDecimal(GlyphChar* text, s32* out);
s32 GetConversionRadix(GlyphChar conversion);

u8 g_hexDigits[] = "0123456789abcdef";
ThreadIds g_threadIds = { 0, 0, 0, 0 };

// Takes an argument from a list, where each has a slot of 8 bytes.
static inline u8* TakeArgSlot(u8** va)
{
    u8* slot = *va;
    *va = slot + 8;
    return slot;
}

// Writes a character count times, or until the sink is full, by way of a buffer.
static inline void AppendRepeated(OutputBuffer* sink, char* scratch, char ch, s32 count)
{
    scratch[0] = ch;
    while (count-- > 0) {
        if (AppendToOutputBuffer(sink, scratch, 1) != 1) {
            break;
        }
    }
}

// Reads a decimal number with an optional minus sign and returns the number of characters read.
s32 ParseSignedDecimal(GlyphChar* text, s32* out)
{
    s32 sign = 1;
    s32 value = 0;
    s32 count = 0;

    if (*text == '-') {
        sign = -1;
    }
    if (sign == -1) {
        text++;
        count = 1;
    }
    while ('0' <= *text && *text <= '9') {
        value = value * 10 + (*text - '0');
        text++;
        count++;
    }
    *out = value * sign;
    return count;
}

// Parses a conversion of a format string, from its '%' on, and returns the number of characters read.
// A width or precision of '*' is taken from the arguments.
s32 ParseFormatSpec(GlyphChar* at, FormatSpec* spec, u8** va)
{
    s32 state = FORMAT_PARSE_PERCENT;
    GlyphChar* p = at;
    s32 next;

    FillMemory(spec, 0, sizeof(FormatSpec));
    if (*at != 0) {
        for (;;) {
            s32 advance = 0;
            next = state;
            switch (state) {
            case FORMAT_PARSE_PERCENT: {
                GlyphChar percent = *p;
                if (percent != '%') {
                    next = FORMAT_PARSE_DONE;
                } else {
                    GlyphChar following = p[1];
                    next = FORMAT_PARSE_FLAGS;
                    if (following == percent) {
                        spec->conversion = following;
                        next = FORMAT_PARSE_DONE;
                        advance = 2;
                    } else {
                        advance = 1;
                    }
                }
                break;
            }
            case FORMAT_PARSE_FLAGS:
                switch (*p) {
                case '-':
                    spec->leftAlign = 1;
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
                    spec->alternate = 1;
                    advance = 1;
                    break;
                case '0':
                    spec->zeroPad = 1;
                    advance = 1;
                    break;
                default:
                    next = FORMAT_PARSE_WIDTH;
                    break;
                }
                break;
            case FORMAT_PARSE_WIDTH:
                if (*p == '*') {
                    s32 width = *(s32*)TakeArgSlot(va);
                    spec->width = width;
                    if (width < 0) {
                        spec->leftAlign = 1;
                        spec->width = abs(width);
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
            case FORMAT_PARSE_PRECISION:
                if (*p == '*') {
                    s32 precision = *(s32*)TakeArgSlot(va);
                    advance = 1;
                    spec->precision = (precision < 0) ? -precision : precision;
                } else {
                    advance = ParseSignedDecimal(p, &spec->precision);
                }
                spec->zeroPrecision = spec->precision == 0;
                next = FORMAT_PARSE_LENGTH;
                break;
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
                    // fall through
                case 'L':
                case 'q':
                    spec->length = FORMAT_LENGTH_LONG;
                    advance++;
                    break;
                case 'M':
                case 'V':
                case 'm':
                case 'v': {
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
            case FORMAT_PARSE_CONVERSION:
                if (*p != '%') {
                    spec->upper = IsUpperChar(*p);
                    spec->conversion = ToLowerChar(*p);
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

// Writes a %s argument, cut to the precision and padded to the width.
void FormatStringArg(FormatSpec* spec, OutputBuffer* sink, const char* str)
{
    u8 padChar;

    if (!str) {
        str = "(null)";
    }
    s32 trailing = 0;
    s32 length = GetStringLength(str);
    s32 leading = 0;
    if (spec->precision && spec->precision < length) {
        length = spec->precision;
    } else if (spec->zeroPrecision) {
        length = 0;
    }
    if (length < spec->width) {
        padChar = spec->zeroPad ? '0' : ' ';
        s32 padding = spec->width - length;
        if (spec->leftAlign) {
            trailing = padding;
        } else {
            leading = padding;
        }
    }
    PadOutputBuffer(sink, padChar, leading);
    AppendToOutputBuffer(sink, (void*)str, length);
    PadOutputBuffer(sink, ' ', trailing);
}

// Turns an integer argument into its magnitude in 64 bits, as the conversion and the size say, and
// returns whether it was negative.
s32 ExtractIntegerSign(FormatSpec* spec, void* arg)
{
    s32 negative = 0;
    if (spec->length != FORMAT_LENGTH_SHORT) {
        if (spec->length < FORMAT_LENGTH_LONG) {
            if (spec->length == FORMAT_LENGTH_INT) {
                ((u32*)arg)[1] = 0;
            }
        }
    } else {
        *(u64*)arg = *(u16*)arg;
    }
    if (spec->conversion == 'd' || spec->conversion == 'i') {
        switch (spec->length) {
        case FORMAT_LENGTH_INT:
            if (*(s32*)arg < 0) {
                *(s32*)arg = -*(s32*)arg;
                negative = 1;
            }
            break;
        case FORMAT_LENGTH_SHORT:
            if (*(s16*)arg < 0) {
                *(s16*)arg = -*(u16*)arg;
                negative = 1;
            }
            break;
        case FORMAT_LENGTH_LONG:
            if (*(s64*)arg < 0) {
                *(s64*)arg = -*(s64*)arg;
                negative = 1;
            }
            break;
        }
    }
    return negative;
}

// Returns the radix an integer conversion writes in.
s32 GetConversionRadix(GlyphChar conversion)
{
    switch (conversion) {
    case 'd':
    case 'i':
    case 'u':
        return 10;
    case 'B':
    case 'b':
        return 2;
    case 'o':
        return 8;
    case 'x':
        return 16;
    }
    return 10;
}

// Writes a number's digits in a radix to buf, which holds capacity of them, and returns how many.
s32 WriteIntegerDigits(u8* buf, s32 capacity, u64 value, u32 radixArg)
{
    u64 radix = radixArg;
    u8* end = buf + capacity;
    u8* first = end;
    u64 rest = value;
    do {
        s64 digit = rest % radix;
        *--first = g_hexDigits[(s32)digit];
        rest /= radix;
    } while (rest != 0 && first >= buf);
    s32 count = end - first;
    if (count != 0 && buf < first) {
        CopyMemory(buf, first, count);
    }
    return count;
}

// Writes an integer: padding, the sign or the alternate form's prefix, zeros up to the precision, the
// digits.
void FormatIntegerArg(FormatSpec* spec, OutputBuffer* sink, u64 value)
{
    char digits[80];
    char prefix[16];
    char padScratch[16];
    s32 zeros;
    s32 prefixLength;
    s32 digitCount;

    // A precision takes the place of zero padding; with one of 0, zero has no digits
    if (spec->zeroPrecision || spec->precision) {
        spec->zeroPad = 0;
    }
    if (spec->zeroPrecision && value == 0) {
        prefixLength = 0;
        zeros = 0;
        digitCount = 0;
    } else {
        s32 negative = ExtractIntegerSign(spec, &value);
        zeros = spec->precision;
        prefix[0] = 0;
        switch (spec->conversion) {
        case 'd':
        case 'i':
            if (negative) {
                strcpy(prefix, "-");
            } else if (spec->plus) {
                strcpy(prefix, "+");
            } else if (spec->space) {
                strcpy(prefix, " ");
            }
            zeros -= GetStringLength(prefix);
            break;
        case 'b':
            if (spec->alternate) {
                strcpy(prefix, "0b");
            }
            break;
        case 'o':
            if (spec->alternate) {
                strcpy(prefix, "0");
            }
            break;
        case 'x':
            if (spec->alternate) {
                strcpy(prefix, "0x");
            }
            break;
        }
        prefixLength = GetStringLength(prefix);
        digitCount = WriteIntegerDigits((u8*)digits, 64, value, GetConversionRadix(spec->conversion));
        zeros -= digitCount;
        zeros = zeros >= 0 ? zeros : 0;
    }
    digits[digitCount] = 0;
    if (spec->upper) {
        UppercaseText(prefix);
        UppercaseText(digits);
    }
    s32 total = prefixLength + zeros + digitCount;
    s32 leading = 0;
    s32 trailing = 0;
    if (total < spec->width) {
        s32 padding = spec->width - total;
        if (spec->leftAlign) {
            trailing = padding;
        } else if (spec->zeroPad && digitCount != 0) {
            zeros += padding;
        } else {
            leading = padding;
        }
    }
    AppendRepeated(sink, padScratch, ' ', leading);
    AppendToOutputBuffer(sink, prefix, prefixLength);
    AppendRepeated(sink, padScratch, '0', zeros);
    AppendToOutputBuffer(sink, digits, digitCount);
    AppendRepeated(sink, padScratch, ' ', trailing);
}

// Returns the power of ten of a number's first digit; 0 for a number that is not positive.
s32 GetDecimalExponent(double value)
{
    s32 exponent;
    if (value > 0.0) {
        double logarithm = LogarithmBase10(value);
        // The conversion truncates: round a negative logarithm down
        exponent = (s32)logarithm;
        if (logarithm < 0.0 && logarithm != exponent) {
            exponent--;
        }
    } else {
        exponent = 0;
    }
    return exponent;
}

// Returns the digit of a number at a place (a power of ten); '0' beyond the 15 digits a double has.
// valueExponent is the place of the number's first digit.
GlyphChar GetDecimalDigit(double value, s32 valueExponent, s32 place)
{
    s32 digit;
    if (valueExponent < place || valueExponent - 15 >= place) {
        digit = 0;
    } else {
        double scaled = TruncateDouble(value * Power(10.0f, (f32)(-place)));
        digit = (s32)(scaled - TruncateDouble(scaled * 0.1) * 10.0);
    }
    return g_hexDigits[digit];
}

// The parts of a double's bits. The exponent's are all set for infinity and for NaN, which has a mantissa.
#define DOUBLE_EXPONENT_MASK 0x7FF0000000000000UL
#define DOUBLE_MANTISSA_MASK 0x000FFFFFFFFFFFFFUL

// Writes the digits of a positive number to buf in the form the conversion asks for (e, f or g), rounded
// to the precision, and returns their count. The g form uses an exponent below 1e-4 or past the
// precision, and drops trailing zeros. The capacity is not checked.
s32 FormatFloatDigits(char* buf, s32 capacity, FormatSpec* spec, double value)
{
    DoubleBits bits;
    bits.d = value;
    if ((bits.u & DOUBLE_EXPONENT_MASK) == DOUBLE_EXPONENT_MASK) {
        CopyString(buf, (bits.u & DOUBLE_MANTISSA_MASK) ? "(nan)" : "(inf)");
        return GetStringLength(buf);
    }
    char* out = buf;
    s32 exponent = GetDecimalExponent(value);
    s32 exponentForm = spec->conversion == 'e';
    if (spec->conversion == 'g' && (exponent < -4 || exponent >= spec->precision)) {
        exponentForm = 1;
        // Bug: the caller's spec stays changed, so each element of a vector written with an exponent lowers the
        // precision of those after it by one.
        spec->precision--;
    }
    s32 firstPlace = exponentForm ? exponent : 0;
    // Rounding up may add a digit
    f32 lastUnit = Power(10.0f, (f32)(firstPlace - spec->precision));
    double rounded = value + lastUnit * 0.5;
    s32 roundedExponent = GetDecimalExponent(rounded);
    if (exponent < GetDecimalExponent(rounded)) {
        exponent = roundedExponent;
    }
    s32 count;
    s32 place;
    // The digits before the point
    if (exponentForm) {
        count = 1;
        place = exponent;
    } else if (exponent >= 0) {
        place = exponent;
        count = exponent + 1;
    } else {
        count = 1;
        place = 0;
    }
    while (count-- > 0) {
        *out++ = GetDecimalDigit(rounded, exponent, place--);
    }
    if (!spec->zeroPrecision) {
        *out++ = '.';
        count = spec->precision;
        while (count-- > 0) {
            *out++ = GetDecimalDigit(rounded, exponent, place--);
        }
        if (spec->conversion == 'g' && buf < out) {
            while (buf < out && ((GlyphChar*)out)[-1] == '0') {
                out--;
            }
            if (buf < out && ((GlyphChar*)out)[-1] == '.') {
                out--;
            }
        }
    }
    // The exponent, in three digits
    if (exponentForm) {
        *out++ = 'e';
        if (exponent < 0) {
            *out++ = '-';
            exponent = -exponent;
        } else {
            *out++ = '+';
        }
        s32 divisor = (s32)Power(10.0f, 2.0f);
        for (s32 digitsLeft = 2; digitsLeft >= 0; digitsLeft--) {
            *out++ = g_hexDigits[exponent / divisor];
            exponent = (exponent % divisor) * 10;
        }
    }
    return out - buf;
}

// Writes a number: padding, its sign, zeros up to the width, its digits.
void FormatFloatArg(FormatSpec* spec, OutputBuffer* sink, double value)
{
    char digits[448];
    char sign[16];
    char padScratch[16];
    s32 zeros = 0;
    if (spec->precision == 0 && !spec->zeroPrecision) {
        spec->precision = 6;
    } else if (spec->zeroPrecision && spec->conversion == 'g') {
        spec->precision = 1;
    }
    s32 negative = value < 0.0;
    if (negative) {
        value = -value;
    }
    sign[0] = 0;
    if (negative) {
        strcpy(sign, "-");
    } else if (spec->plus) {
        strcpy(sign, "+");
    } else if (spec->space) {
        strcpy(sign, " ");
    }
    s32 signLength = GetStringLength(sign);
    s32 digitCount = FormatFloatDigits(digits, 437, spec, value);
    digits[digitCount] = 0;
    if (spec->upper) {
        UppercaseText(digits);
    }
    s32 total = signLength + digitCount;
    s32 leading = 0;
    s32 trailing = 0;
    if (total < spec->width) {
        s32 padding = spec->width - total;
        if (spec->leftAlign) {
            trailing = padding;
        } else if (spec->zeroPad && digitCount != 0) {
            zeros = padding;
        } else {
            leading = padding;
        }
    }
    AppendRepeated(sink, padScratch, ' ', leading);
    AppendToOutputBuffer(sink, sign, signLength);
    AppendRepeated(sink, padScratch, '0', zeros);
    AppendToOutputBuffer(sink, digits, digitCount);
    AppendRepeated(sink, padScratch, ' ', trailing);
}

// Writes a conversion, taking its argument from the list; one the formatter does not know is copied as it
// was written. A vector or a matrix is a pointer to floats, written as rows in braces.
void FormatConversionArg(FormatSpec* spec, OutputBuffer* sink, u8** va, const char* conversion,
                         s32 conversionLength)
{
    u64 integer;
    switch (spec->conversion) {
    case '%':
        AppendToOutputBuffer(sink, &spec->conversion, 1);
        return;
    case 'c': {
        GlyphChar ch = *(GlyphChar*)TakeArgSlot(va);
        AppendToOutputBuffer(sink, &ch, 1);
        return;
    }
    case 's':
        FormatStringArg(spec, sink, *(const char**)TakeArgSlot(va));
        return;
    case 'p':
        spec->precision = 8;
        spec->conversion = 'x';
        spec->length = FORMAT_LENGTH_INT;
        // fall through
    case 'b': case 'd': case 'i': case 'o': case 'u': case 'x':
        switch (spec->length) {
        case FORMAT_LENGTH_INT:
        case FORMAT_LENGTH_SHORT:
            integer = *(u32*)TakeArgSlot(va);
            break;
        case FORMAT_LENGTH_LONG:
            integer = *(u64*)TakeArgSlot(va);
            break;
        }
        FormatIntegerArg(spec, sink, integer);
        return;
    case 'e': case 'f': case 'g':
        if (spec->vectorCount) {
            const char* newline = "\n";
            const char* rowSeparator = ",\n";
            const char* rowOpen = "{ ";
            const char* separator = ", ";
            const char* rowClose = " }";
            f32* element = *(f32**)TakeArgSlot(va);
            if (spec->matrixRows >= 2) {
                AppendToOutputBuffer(sink, (void*)newline, GetStringLength(newline));
            }
            for (s32 row = 0; row < spec->matrixRows; row++) {
                if (row != 0) {
                    AppendToOutputBuffer(sink, (void*)rowSeparator, GetStringLength(rowSeparator));
                }
                AppendToOutputBuffer(sink, (void*)rowOpen, GetStringLength(rowOpen));
                for (s32 column = 0; column < spec->vectorCount; column++) {
                    if (column != 0) {
                        AppendToOutputBuffer(sink, (void*)separator, GetStringLength(separator));
                    }
                    FormatFloatArg(spec, sink, *element++);
                }
                AppendToOutputBuffer(sink, (void*)rowClose, GetStringLength(rowClose));
            }
            if (spec->matrixRows >= 2) {
                AppendToOutputBuffer(sink, (void*)newline, GetStringLength(newline));
            }
        } else {
            FormatFloatArg(spec, sink, *(double*)TakeArgSlot(va));
        }
        return;
    // Stores the number of characters written so far
    case 'n':
        switch (spec->length) {
        case FORMAT_LENGTH_INT:
            **(s32**)TakeArgSlot(va) = sink->count;
            break;
        case FORMAT_LENGTH_SHORT: {
            s16* target = *(s16**)TakeArgSlot(va);
            s32 count = sink->count;
            *target = count;
            break;
        }
        case FORMAT_LENGTH_LONG:
            **(s64**)TakeArgSlot(va) = sink->count;
            break;
        }
        return;
    default:
        AppendToOutputBuffer(sink, (void*)conversion, conversionLength);
        return;
    }
}

// Writes a format string and its arguments to the sink, and returns the number of characters written.
s32 FormatToOutputBuffer(OutputBuffer* sink, const char* fmt, void* args)
{
    FormatSpec spec;
    const char* cursor = fmt;

    if (*(const GlyphChar*)cursor != 0) {
        do {
            char* percent = FindCharInString(cursor, '%');
            s32 textLength = percent - cursor;
            if (!percent) {
                textLength = GetStringLength(cursor);
                percent = (char*)cursor + textLength;
            }
            if (textLength != 0) {
                if (AppendToOutputBuffer(sink, (void*)cursor, textLength) < textLength) {
                    break;
                }
                cursor = percent;
            }
            if (*(const GlyphChar*)cursor == '%') {
                s32 specLength = ParseFormatSpec((GlyphChar*)cursor, &spec, (u8**)&args);
                FormatConversionArg(&spec, sink, (u8**)&args, cursor, specLength);
                cursor += specLength;
            }
        } while (*(const GlyphChar*)cursor != 0);
    }
    FlushOutputBuffer(sink);
    return sink->count;
}

// Prints a format string to the debug output, and returns the number of characters printed.
s32 PrintFormattedVa(const char* fmt, void* ap)
{
    OutputBuffer storage(OUTPUT_BUFFER_NO_FILE);
    return FormatToOutputBuffer(&storage, fmt, ap);
}

extern "C" s32 PrintFormatted(const char* fmt, ...)
{
    void* ap = VA_START(fmt);
    return PrintFormattedVa(fmt, ap);
}

// Formats into a string with no limit, and returns its length.
s32 FormatToStringVa(char* dst, const char* fmt, void* ap)
{
    OutputBuffer storage((u8*)dst, 0);
    s32 length = FormatToOutputBuffer(&storage, fmt, ap);
    dst += length;
    *dst = 0;
    return length;
}

s32 FormatToString(char* dst, const char* fmt, ...)
{
    void* ap = VA_START(fmt);
    return FormatToStringVa(dst, fmt, ap);
}

// Formats into a string that holds cap bytes, and returns its length, or -1 when it did not fit and was cut
// off.
s32 FormatToStringBoundedVa(char* dst, s32 cap, const char* fmt, void* ap)
{
    OutputBuffer storage((u8*)dst, cap);
    s32 length = FormatToOutputBuffer(&storage, fmt, ap);
    if (length >= cap) {
        length = -1;
        dst[cap - 1] = 0;
    } else {
        dst[length] = 0;
    }
    return length;
}

s32 FormatToStringBounded(char* dst, s32 cap, const char* fmt, ...)
{
    void* ap = VA_START(fmt);
    return FormatToStringBoundedVa(dst, cap, fmt, ap);
}

extern "C" s32 GetStringLength(const char* s)
{
    s32 length = 0;
    while (*(const GlyphChar*)s) {
        s++;
        length++;
    }
    return length;
}

void* CopyString(void* dst, const char* src)
{
    s32 length = GetStringLength(src);
    CopyMemory(dst, (void*)src, length + 1);
    return dst;
}

void* AppendString(char* dst, const char* src)
{
    s32 dstLength = GetStringLength(dst);
    s32 srcLength = GetStringLength(src);
    CopyMemory(dst + dstLength, (void*)src, srcLength + 1);
    return dst;
}

// Returns where a character first is in a string, or null.
char* FindCharInString(const char* s, s32 ch)
{
    while (*(const GlyphChar*)s != 0) {
        if (*(const GlyphChar*)s == ch) {
            return (char*)s;
        }
        s++;
    }
    return NULL;
}

#ifdef VERSION_EU
// The string functions for 16-bit characters.

u32 GetWideStringLength(const u16* s)
{
    s32 length = 0;
    while (*s != 0) {
        s++;
        length++;
    }
    return length;
}

void* CopyWideString(void* dst, const u16* src)
{
    CopyMemory(dst, (void*)src, (GetWideStringLength(src) + 1) * sizeof(u16));
    return dst;
}

u16* AppendWideString(u16* dst, const u16* src)
{
    s32 dstLength = GetWideStringLength(dst);
    s32 srcLength = GetWideStringLength(src);
    CopyMemory(dst + dstLength, src, (srcLength + 1) * sizeof(u16));
    return dst;
}

// Returns the difference between the first characters that differ in two strings; 0 for equal ones.
s32 CompareWideStrings(const u16* a, const u16* b)
{
    while (*a != 0 || *b != 0) {
        s32 difference = *a - *b;
        if (difference != 0) {
            return difference;
        }
        a++;
        b++;
    }
    return 0;
}

u16* CopyStringToWide(u16* dst, const char* src)
{
    const u8* in = (const u8*)src;
    u16* out = dst;
    while (*in != 0) {
        *out++ = *in++;
    }
    *out = 0;
    return dst;
}

u16* AppendStringToWide(u16* dst, const char* src)
{
    const u8* in = (const u8*)src;
    u16* out = dst + GetWideStringLength(dst);
    while (*in != 0) {
        *out++ = *in++;
    }
    *out = 0;
    return dst;
}

// The full-width space.
#define WIDE_IDEOGRAPHIC_SPACE 0x3000

// Returns whether a character is a space, plain or full-width.
s32 IsWideCharSpace(s32 wide)
{
    u16 c = (u16)wide;
    if (c < 0x80) {
        return (g_charClassTable + 1)[c] & CHAR_CLASS_SPACE;
    }
    return c == WIDE_IDEOGRAPHIC_SPACE;
}

// Returns whether a character is a digit, plain or full-width (0xFF10 to 0xFF19).
u32 IsWideCharDigit(s32 wide)
{
    u16 c = (u16)wide;
    if (c < 0x80) {
        return (g_charClassTable + 1)[c] & CHAR_CLASS_DIGIT;
    }
    return (u16)(c - 0xFF10) < 10;
}

void UppercaseByteString(char* text)
{
    u8* s = (u8*)text;
    while (*s != 0) {
        u8 c = *s;
        s32 upper = c - CHAR_CASE_OFFSET;
        if (((g_charClassTable + 1)[c] & CHAR_CLASS_LOWER) == 0) {
            upper = c;
        }
        *s = upper;
        s++;
    }
}
#else
void UppercaseString(char* text)
{
    while (*text != 0) {
        s32 ch = *text;
        s32 upper = ch;
        if ((g_charClassTable + 1)[ch] & CHAR_CLASS_LOWER) {
            upper = ch - CHAR_CASE_OFFSET;
        }
        *text = upper;
        text++;
    }
}
#endif

s32 CreateLockSemaphore(s32 initCount, s32 maxCount)
{
    SemaphoreParams params;

    FillMemory(&params, 0, sizeof(params));
    params.initCount = initCount;
    params.maxCount = maxCount;
    return NewSemaphore(&params);
}

void InitRecursiveLock(RecursiveLock* self)
{
    self->holder = RECURSIVE_LOCK_NO_HOLDER;
    self->sema = CreateLockSemaphore(1, 1);
}

// Takes the lock, or takes it once more when this thread already holds it.
void EnterRecursiveLock(RecursiveLock* self)
{
    s32 thread = GetCurrentThreadId();
    if (thread != self->holder) {
        AwaitSemaphore(self->sema);
        self->holder = thread;
        self->count = 1;
    } else {
        self->count++;
    }
}

// Releases the lock once. It is free when the thread has released it as often as it took it.
void LeaveRecursiveLock(RecursiveLock* self)
{
    if (--self->count == 0) {
        self->holder = RECURSIVE_LOCK_NO_HOLDER;
        PostSemaphore(self->sema);
    }
}

// The lower number runs first.
#define MAIN_THREAD_PRIORITY 4
#define RENDER_THREAD_PRIORITY 2

// Makes the calling thread the main one and creates the render thread, which InitRenderFrames starts.
void CreateRenderThread(void)
{
    ThreadParams params;

    g_threadIds.main = GetCurrentThreadId();
    SetThreadPriority(g_threadIds.main, MAIN_THREAD_PRIORITY);
    FillMemory(&params, 0, sizeof(params));
    params.stackSize = sizeof(g_renderThreadStack);
    params.stack = g_renderThreadStack;
    params.priority = RENDER_THREAD_PRIORITY;
    params.gp = g_globalPointer;
    params.entry = RunRenderThread;
    g_threadIds.render = MakeThread(&params);
}
