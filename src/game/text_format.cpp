// SPDX-License-Identifier: CC0-1.0
// The file from 0x1E08F8 to 0x1E2420 (its .rodata from 0x24E1C0, its .data from 0x275940): the
// text formatter (ParseFormatSpec to FormatToStringBounded, its digits g_hexDigits, its jump
// tables and strings), the string functions, the recursive lock and the render thread. It starts
// at an exact edge (commentary_best_time.cpp's end) and could itself be several files. Its end in
// the code is a choice: on_off_object.cpp's .data provably starts at 0x275970 (that file says why);
// this file's .rodata ends with FormatConversionArg's jump table (0x24E4A0), and no function from
// 0x1E1DB8 to 0x1E2420 reads the next file's data, so any function start in that range can begin
// the next file. The cut is at 0x1E2420, after CreateRenderThread, the last reader of this file's
// .data (g_mainAndRenderThreads), where the on-off objects begin. Its name is ours, after the text
// formatter, which holds most of its code.
#include "common.h"
#include "asm_func.h"
#include "on_off_object.h"
#include "collider.h"
#include "world.h"
#include "camera_controller.h"
#include "camera.h"
#include "globals.h"
#include "buffered_stream.h"
#include "key_id.h"
#include "load_progress.h"
#include "output_buffer.h"
#include "game_progress.h"
#include "flag_table.h"
#include "semaphore_params.h"
#include "thread_params.h"
#include "memory_card.h"
#include "screen_element.h"
#include "vu0.h"
#include "fpu.h"
#include "pad_record.h"
#include "ramp_profile.h"
#include "value_range.h"
#include "functions/heap.h"
#include "functions/output_buffer.h"
#include "functions/render_frame.h"
#include "functions/math_helpers.h"
#include "double_bits.h"
#include "char_class.h"

// The stack room of an output buffer as the format functions declare one: its header and the
// 0x400 bytes AppendToOutputBuffer fills before it flushes.
struct OutputBufferStorage { u8 bytes[0x420]; };

// InitOutputBuffer's handle for no file: FlushOutputBuffer sends the text to the debug print.
#define OUTPUT_BUFFER_NO_FILE -1
// DestroyOutputBuffer's flags for a buffer on the stack: flush it, and leave bit 0 (free) clear.
#define OUTPUT_BUFFER_DESTROY_KEEP 2

// A lock one thread may take again (InitRecursiveLock, EnterRecursiveLock, LeaveRecursiveLock):
// how many times its holder took it, the holder's thread id and the semaphore.
struct RecursiveLock { s32 count; s32 holder; s32 sema; };
typedef char check_RecursiveLock[sizeof(RecursiveLock) == 0xC ? 1 : -1];

// RecursiveLock::holder when no thread holds the lock.
#define RECURSIVE_LOCK_NO_HOLDER -1

extern u8 g_charClassFlags[];

// Whether the character is an upper-case letter.
static inline s32 IsUpperChar(s32 ch) { return g_charClassFlags[ch] & CHAR_CLASS_UPPER; }

// The character with an upper-case letter turned into lower case.
static inline s32 ToLowerChar(s32 ch) { return IsUpperChar(ch) ? ch + CHAR_CASE_OFFSET : ch; }

// The steps of ParseFormatSpec's state machine, in the order a conversion is written.
enum FormatParseState {
    FORMAT_PARSE_PERCENT,       // the '%'
    FORMAT_PARSE_FLAGS,         // - + space # 0
    FORMAT_PARSE_WIDTH,         // the width and an optional '.'
    FORMAT_PARSE_PRECISION,     // the precision after the '.'
    FORMAT_PARSE_LENGTH,        // h, l, ll, L, q, v, V, m, M
    FORMAT_PARSE_CONVERSION,    // the conversion letter
    FORMAT_PARSE_DONE,
};

// FormatSpec::length: the size of an integer argument.
enum FormatLength {
    FORMAT_LENGTH_INT,      // 32 bits (no modifier)
    FORMAT_LENGTH_SHORT,    // 16 bits (h)
    FORMAT_LENGTH_LONG,     // 64 bits (l, ll, L, q)
};

// A conversion of the formatter (FormatToOutputBuffer): ParseFormatSpec parses it from a '%' on, and
// FormatConversionArg hands it to the writer of its kind (FormatStringArg strings, FormatIntegerArg
// integers, FormatFloatArg floats).
struct FormatSpec {
    s32 left;       // 0x00: '-'
    s32 plus;       // 0x04: '+'
    s32 space;      // 0x08: ' '
    s32 alt;        // 0x0C: '#'
    s32 zero;       // 0x10: '0'
    s32 noprec;     // 0x14: the precision given as zero
    s32 width;      // 0x18
    s32 prec;       // 0x1C
    s32 length;     // 0x20: 1 'h', 2 'l' or 'L'
    s32 vectorCount; // 0x24: a vector's count (3, or 4 for an upper-case letter)
    s32 matrixRows; // 0x28: a matrix's rows ('v' for one)
    u8 conv;        // 0x2C: the conversion letter, in lower case
    s8 pad2D[3];
    s32 upper;      // 0x30: the letter was upper case
};

struct PaddedOutput : OutputBuffer {
    void Pad(u8 ch, s32 count)
    {
        u8 buf = ch;
        while (count-- > 0) {
            if (AppendToOutputBuffer(this, (void*)&buf, 1) != 1) {
                break;
            }
        }
    }
};

extern u8 g_renderThreadStack[];
extern u8 g_globalPointer[];

// A character as the formatter and the string functions read it: PAL reads it as an unsigned byte
// (matching/docs/VERSIONS.md).
#ifdef VERSION_EU
typedef u8 FormatChar;
#else
typedef s8 FormatChar;
#endif

s32 FormatToOutputBuffer(OutputBuffer* ctx, const char* fmt, void* args);
s32 PrintFormattedVa(const char* fmt, void* ap);
s32 FormatToStringVa(char* dst, const char* fmt, void* ap);
s32 FormatToStringBoundedVa(char* dst, s32 cap, const char* fmt, void* ap);
s32 ParseFormatSpec(FormatChar* at, FormatSpec* spec, s32** va);
void FormatConversionArg(FormatSpec* spec, OutputBuffer* sink, u8** va, const char* conversion, s32 conversionLength);
s32 ParseSignedDecimal(FormatChar* text, s32* out);
s32 ExtractIntegerSign(FormatSpec* spec, void* arg);
s32 GetConversionRadix(FormatChar conv);
s32 WriteIntegerDigits(u8* buf, s32 capacity, u64 value, u32 radixArg);
void FormatStringArg(FormatSpec* spec, PaddedOutput* sink, const char* str);
void FormatIntegerArg(FormatSpec* spec, OutputBuffer* sink, u64 value);
void FormatFloatArg(FormatSpec* spec, OutputBuffer* sink, double value);
s32 FormatFloatDigits(char* buf, s32 capacity, FormatSpec* spec, double value);
s32 GetDecimalExponent(double value);
char* FindCharInString(const char* s, s32 ch);
void* CopyString(void* dst, const char* src);
void UppercaseString(char* text);
s32 CreateLockSemaphore(s32 initCount, s32 maxCount);
void SetThreadPriority(s32 thread, s32 priority);
s32 MakeThread(ThreadParams* params);

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" s32 GetStringLength(const char* s);
extern "C" s32 NewSemaphore(void* self);
extern "C" s32 PostSemaphore(s32 sema);
extern "C" s32 AwaitSemaphore(s32 sema);
extern "C" s32 GetCurrentThreadId(void);
extern "C" u64 DivideUnsigned64(u64 num, u64 den);
extern "C" s64 RemainderUnsigned64(u64 num, u64 den);
extern "C" f32 Power(f32 x, f32 y);
extern "C" f32 LogarithmBase10(f32 x);
extern "C" double ConvertFloatToDouble(f32 x);
extern "C" f32 ConvertDoubleToFloat(double a);
extern "C" s32 ConvertDoubleToS32(double a);
extern "C" double ConvertS32ToDouble(s32 a);
extern "C" double AddDoubles(double a, double b);
extern "C" double SubtractDoubles(double a, double b);
extern "C" double MultiplyDoubles(double a, double b);
extern "C" s32 CompareDoubles(double a, double b);

// The file's .data.
u8 g_hexDigits[0x18] = "0123456789abcdef";
ThreadIds g_mainAndRenderThreads = { 0, 0 };
u8 g_backgroundJobThread[4] = { 0 };
s32 g_movieDecodeThread = 0;

// Takes the next int argument of the format's argument list, whose slots are 8 bytes.
static inline s32 TakeIntArg(s32** va)
{
    s32* arg = *va;
    *va = arg + 2;
    return *arg;
}

// Appends count copies of ch to the sink one at a time through scratch, stopping when the sink
// takes no more.
static inline void AppendRepeated(OutputBuffer* sink, char* scratch, char ch, s32 count)
{
    scratch[0] = ch;
    while (count-- > 0) {
        if (AppendToOutputBuffer(sink, scratch, 1) != 1) {
            break;
        }
    }
}

// Takes the next 8-byte slot of the format's argument list and gives its address.
static inline u8* TakeArgSlot(u8** va)
{
    u8* slot = *va;
    *va = slot + 8;
    return slot;
}

// Reads an optional minus sign and decimal digits from text into *out and gives how many characters
// were read (a width or precision of a conversion).
#ifdef VERSION_EU
// PAL reads the characters as unsigned bytes.
s32 ParseSignedDecimal(FormatChar* text, s32* out)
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
    if ((u32)(*text - '0') < 10) {
        do {
            value = value * 10 + (*text - '0');
            text++;
            count++;
        } while ((u32)(*text - '0') < 10);
    }
    *out = value * sign;
    return count;
}
#else
s32 ParseSignedDecimal(FormatChar* text, s32* out)
{
    s32 sign = 1;
    s32 value = 0;
    s32 count = 0;
    u8 ch;

    if (*text == '-') {
        sign = -1;
    }
    if (sign == -1) {
        text++;
        count = 1;
    }
    ch = *text;
    while ((u32)(ch - '0') < 10) {
        value = value * 10 + ((s8)ch - '0');
        text++;
        ch = *text;
        count++;
    }
    *out = value * sign;
    return count;
}
#endif

// Parses the format conversion starting at the '%' into spec and returns how many characters it
// used. A small state machine reads the flags (- + space # 0), width and precision (a number or *
// from the arguments), the length modifier (including vector and matrix counts) and the conversion
// letter, whose upper case sets the upper flag.
s32 ParseFormatSpec(FormatChar* at, FormatSpec* spec, s32** va)
{
    s32 state = FORMAT_PARSE_PERCENT;
    FormatChar* p = at;
    s32 next;

    FillMemory(spec, 0, sizeof(FormatSpec));
    if (*at != 0) {
        for (;;) {
            s32 advance = 0;
            next = state;
            switch (state) {
            // The '%' (a "%%" is complete at once)
            case FORMAT_PARSE_PERCENT: {
                FormatChar percent = *p;
                if (percent != '%') {
                    next = FORMAT_PARSE_DONE;
                } else {
                    FormatChar following = p[1];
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
                        spec->left = 1;
                        spec->width = __builtin_abs(width);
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

// Writes a %s argument: "(null)" for a null pointer, truncated to the precision, padded to the
// width on the left (zeros if the zero flag is set) or on the right.
void FormatStringArg(FormatSpec* spec, PaddedOutput* sink, const char* str)
{
    s32 length;
    s32 trailing;
    s32 leading;
    u8 padChar;

    if (str == 0) {
        str = "(null)";
    }
    trailing = 0;
    length = GetStringLength(str);
    leading = 0;
    if (spec->prec != 0 && spec->prec < length) {
        length = spec->prec;
    } else if (spec->noprec != 0) {
        length = 0;
    }
    if (length < spec->width) {
        padChar = (spec->zero != 0) ? '0' : ' ';
        s32 padding = spec->width - length;
        if (spec->left != 0) {
            trailing = padding;
        } else {
            leading = padding;
        }
    }
    sink->Pad(padChar, leading);
    AppendToOutputBuffer(sink, (void*)str, length);
    sink->Pad(' ', trailing);
}

// Prepares an integer argument for printing as an unsigned number: for the short length it
// zero-extends the low 16 bits, and for d and i of the three lengths (16, 32, 64 bits) it negates a
// negative value in place. Gives 1 if it was negative.
s32 ExtractIntegerSign(FormatSpec* spec, void* arg)
{
    s32 negative = 0;
    // Widen the argument to 64 bits: a short's low 16 bits, an int's high word cleared
    if (spec->length != FORMAT_LENGTH_SHORT) {
        if (spec->length < FORMAT_LENGTH_LONG) {
            if (spec->length == FORMAT_LENGTH_INT) {
                ((u32*)arg)[1] = 0;
            }
        }
    } else {
        *(u64*)arg = *(u16*)arg;
    }
    // Signed conversions print the magnitude
    if (spec->conv == 'd' || spec->conv == 'i') {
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

// Gives the radix a format conversion letter stands for: 2 for b or B, 8 for o, 16 for x, and 10
// for d, i, u and anything else.
s32 GetConversionRadix(FormatChar conv)
{
    switch (conv) {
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

// Writes value in the given radix into buf, most significant digit first, and gives the digit
// count. The digits are produced from the end of the buffer backwards and then moved to the front.
s32 WriteIntegerDigits(u8* buf, s32 capacity, u64 value, u32 radixArg)
{
    u64 radix = radixArg;
    u8* first = buf + capacity;
    u8* end = first;
    u64 rest = value;
    do {
        s64 digit = RemainderUnsigned64(rest, radix);
        first--;
        *first = g_hexDigits[(s32)digit];
        rest = DivideUnsigned64(rest, radix);
    } while (rest != 0 && first >= buf);
    s32 count = end - first;
    if (count != 0 && buf < first) {
        CopyMemory(buf, first, count);
    }
    return count;
}

// Writes one integer conversion into the sink, honoring the spec: sign (d, i), the alternate
// prefix (0b, 0, 0x), precision as minimum digits, width with left, zero or space padding, upper
// case, and the case of a zero value with an explicit precision of zero printing nothing.
void FormatIntegerArg(FormatSpec* spec, OutputBuffer* sink, u64 value)
{
    char digits[0x50];
    char prefix[0x10];
    char padScratch[0x10];
    s32 total;
    s32 leading;
    s32 trailing;
    s32 zeros;
    s32 prefixLength;
    s32 digitCount;

    // A precision turns zero padding off; a zero with an explicit precision of 0 prints no digits
    if (spec->noprec != 0 || spec->prec != 0) {
        spec->zero = 0;
    }
    if (spec->noprec != 0 && value == 0) {
        prefixLength = 0;
        zeros = 0;
        digitCount = 0;
    } else {
        // The sign or the alternate prefix, then the digits; zeros make up the precision
        s32 negative = ExtractIntegerSign(spec, &value);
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
        digitCount = WriteIntegerDigits((u8*)digits, 64, value, GetConversionRadix(spec->conv));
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

// Gives the decimal exponent of value, the floor of its base 10 logarithm; 0 for a value that is not
// positive.
s32 GetDecimalExponent(double value)
{
    s32 exponent;
    if (CompareDoubles(value, 0.0) > 0) {
        double logarithm = ConvertFloatToDouble(LogarithmBase10(ConvertDoubleToFloat(value)));
        // The conversion truncates toward zero; a negative fraction rounds down one more
        exponent = ConvertDoubleToS32(logarithm);
        if (CompareDoubles(logarithm, 0.0) < 0
            && CompareDoubles(logarithm, ConvertS32ToDouble(exponent)) != 0)
            exponent--;
    } else {
        exponent = 0;
    }
    return exponent;
}

// Gives the character of value's decimal digit at the given place (the power of ten it counts),
// valueExponent being value's decimal exponent: '0' outside the 15 places that follow the first
// digit, else value scaled by 10^-place, truncated, modulo 10.
FormatChar GetDecimalDigit(double value, s32 valueExponent, s32 place)
{
    s32 digit;
    if (valueExponent < place || valueExponent - 15 >= place) {
        digit = 0;
    } else {
        double scaled = TruncateDouble(MultiplyDoubles(value, ConvertFloatToDouble(Power(10.0f, (f32)(-place)))));
        // scaled - floor(scaled / 10) * 10
        double tens = MultiplyDoubles(TruncateDouble(MultiplyDoubles(scaled, 0.1)), 10.0);
        digit = ConvertDoubleToS32(SubtractDoubles(scaled, tens));
    }
    return g_hexDigits[digit];
}

// A double's exponent bits (all set for infinity and NaN) and its mantissa bits (nonzero for NaN).
#define DOUBLE_EXPONENT_MASK 0x7FF0000000000000UL
#define DOUBLE_MANTISSA_MASK 0x000FFFFFFFFFFFFFUL

// Writes the digits of a float conversion (e, f or g, per spec) into buf, rounding by adding half a
// unit of the last digit, and returns the length. Gives "(nan)" or "(inf)" for those values. For g
// it picks exponent form when the exponent is below -4 or at least the precision and strips
// trailing zeros.
s32 FormatFloatDigits(char* buf, s32 capacity, FormatSpec* spec, double value)
{
    DoubleBits bits;
    bits.d = value;
    // Infinity and NaN
    if ((bits.u & DOUBLE_EXPONENT_MASK) == DOUBLE_EXPONENT_MASK) {
        const char* name = (bits.u & DOUBLE_MANTISSA_MASK) ? "(nan)" : "(inf)";
        CopyString(buf, name);
        return GetStringLength(buf);
    }
    char* out = buf;
    // Exponent form for e, and for g when the exponent is out of the precision's range
    s32 exponent = GetDecimalExponent(value);
    s32 exponentForm = spec->conv == 'e';
    if (spec->conv == 'g') {
        if (exponent < -4 || exponent >= spec->prec) {
            exponentForm = 1;
            spec->prec = spec->prec - 1;
        }
    }
    s32 firstPlace = 0;
    if (exponentForm) firstPlace = exponent;
    // Round by half a unit of the last digit kept, which may carry the exponent up
    f32 lastUnit = Power(10.0f, (f32)(firstPlace - spec->prec));
    double rounded = AddDoubles(value, MultiplyDoubles(ConvertFloatToDouble(lastUnit), 0.5));
    s32 roundedExponent = GetDecimalExponent(rounded);
    if (exponent < GetDecimalExponent(rounded)) exponent = roundedExponent;
    s32 count, place;
    // The digits before the point: one in exponent form, else the integer part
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
    // The point and the precision's digits (g strips trailing zeros and a bare point)
    if (spec->noprec == 0) {
        *out++ = '.';
        count = spec->prec;
        while (count-- > 0) {
            *out++ = GetDecimalDigit(rounded, exponent, place--);
        }
        if (spec->conv == 'g' && buf < out) {
#ifdef VERSION_EU
            // PAL reads the trailing '0' and '.' as unsigned bytes
            while (buf < out && ((u8*)out)[-1] == '0') out--;
            if (buf < out && ((u8*)out)[-1] == '.') out--;
#else
            while (buf < out && out[-1] == '0') out--;
            if (buf < out && out[-1] == '.') out--;
#endif
        }
    }
    // The exponent: e, its sign and three digits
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

// Writes one floating-point conversion into the sink: default precision 6 (1 for g without one),
// the sign (- + or space), the digits from FormatFloatDigits, then padding to the width with spaces
// or zeros, or to the right when left-aligned.
void FormatFloatArg(FormatSpec* spec, OutputBuffer* sink, double value)
{
    char digits[0x1C0];
    char sign[16];
    char padScratch[16];
    s32 zeros = 0;
    s32 trailing;
    s32 leading;
    s32 digitCount;
    s32 signLength;
    s32 width;
    s32 total;
    s32 negative;
    // The default precision, 6 (1 for g with an explicit 0)
    if (spec->prec == 0 && spec->noprec == 0) {
        spec->prec = 6;
    } else if (spec->noprec != 0 && spec->conv == 'g') {
        spec->prec = 1;
    }
    // The sign, then the digits
    negative = value < 0.0;
    if (negative) value = 0.0 - value;
    sign[0] = 0;
    if (negative) __builtin_strcpy(sign, "-");
    else if (spec->plus) __builtin_strcpy(sign, "+");
    else if (spec->space) __builtin_strcpy(sign, " ");
    signLength = GetStringLength(sign);
    // (The capacity, 0x1B5, is passed but FormatFloatDigits does not check it.)
    digitCount = FormatFloatDigits(digits, 0x1B5, spec, value);
    digits[digitCount] = 0;
    if (spec->upper) UppercaseString(digits);
    // Pad to the width: spaces before or after, or zeros after the sign
    width = spec->width;
    total = signLength + digitCount;
    leading = 0;
    trailing = 0;
    if (total < width) {
        s32 padding = width - total;
        if (spec->left) trailing = padding;
        else if (spec->zero && digitCount != 0) zeros = padding;
        else leading = padding;
    }
    // Spaces, sign, zeros, digits, spaces
    AppendRepeated(sink, padScratch, ' ', leading);
    AppendToOutputBuffer(sink, sign, signLength);
    AppendRepeated(sink, padScratch, '0', zeros);
    AppendToOutputBuffer(sink, digits, digitCount);
    AppendRepeated(sink, padScratch, ' ', trailing);
}

// Writes one parsed conversion of a printf-style format: %% and %c directly, %s via
// FormatStringArg, %p as hex with precision 8, b d i o u x via FormatIntegerArg, e f g via
// FormatFloatArg (vectors and matrices as braces, one row per line, where vectorCount is set), %n
// stores the count, an unknown conversion is copied as text. Arguments are 8-byte slots.
void FormatConversionArg(FormatSpec* spec, OutputBuffer* sink, u8** va, const char* conversion, s32 conversionLength)
{
    u64 integer;
    switch (spec->conv) {
    case '%':
        AppendToOutputBuffer(sink, (void*)&spec->conv, 1);
        return;
    case 'c': {
        signed char scratch[16];
        s32 ch = *(FormatChar*)TakeArgSlot(va);
        scratch[0] = ch;
        AppendToOutputBuffer(sink, (void*)scratch, 1);
        return;
    }
    case 's':
        FormatStringArg(spec, (PaddedOutput*)sink, *(const char**)TakeArgSlot(va));
        return;
    // A pointer prints as 8 hex digits
    case 'p':
        spec->prec = 8;
        spec->conv = 'x';
        spec->length = FORMAT_LENGTH_INT;
        // fall through
    case 'b': case 'd': case 'i': case 'o': case 'u': case 'x':
        // A short is read as its whole 32-bit slot; ExtractIntegerSign narrows it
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
        // A vector or matrix: a pointer to floats, printed as rows in braces
        if (spec->vectorCount != 0) {
            const char* newline = "\n";
            u8* slot = TakeArgSlot(va);
            const char* rowSeparator = ",\n";
            const char* rowOpen = "{ ";
            const char* separator = ", ";
            const char* rowClose = " }";
            f32* element = *(f32**)slot;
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
                    FormatFloatArg(spec, sink, ConvertFloatToDouble(*element++));
                }
                AppendToOutputBuffer(sink, (void*)rowClose, GetStringLength(rowClose));
            }
            if (spec->matrixRows >= 2) {
                AppendToOutputBuffer(sink, (void*)newline, GetStringLength(newline));
            }
        } else {
            u8* slot = TakeArgSlot(va);
            FormatFloatArg(spec, sink, *(double*)slot);
        }
        return;
    // Stores the count of characters written so far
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

// The core of the formatted output: copies the plain text between conversions to the sink and
// handles each '%' conversion with ParseFormatSpec and FormatConversionArg, stopping if the sink
// fills; then flushes the sink and gives back the character count.
s32 FormatToOutputBuffer(OutputBuffer* sink, const char* fmt, void* args)
{
    FormatSpec spec;
    void* va = args;
    const char* cursor = fmt;

    if (*(const FormatChar*)cursor != 0) {
        do {
            // Copy the text up to the next '%' (or the end), then format that conversion
            char* percent = FindCharInString(cursor, '%');
            s32 textLength = percent - cursor;
            if (percent == 0) {
                textLength = GetStringLength(cursor);
                percent = (char*)cursor + textLength;
            }
            if (textLength != 0) {
                if (AppendToOutputBuffer(sink, (void*)cursor, textLength) < textLength) {
                    break;
                }
                cursor = percent;
            }
            if (*(const FormatChar*)cursor == '%') {
                s32 specLength = ParseFormatSpec((FormatChar*)cursor, &spec, (s32**)&va);
                FormatConversionArg(&spec, sink, (u8**)&va, cursor, specLength);
                cursor = cursor + specLength;
            }
        } while (*(const FormatChar*)cursor != 0);
    }
    FlushOutputBuffer(sink);
    return sink->count;
}

// Formats to the debug print (an output buffer with no file) and gives the character count.
s32 PrintFormattedVa(const char* fmt, void* ap)
{
    OutputBufferStorage storage;
    InitOutputBuffer((OutputBuffer*)&storage, OUTPUT_BUFFER_NO_FILE);
    s32 count = FormatToOutputBuffer((OutputBuffer*)&storage, fmt, ap);
    DestroyOutputBuffer((OutputBuffer*)&storage, OUTPUT_BUFFER_DESTROY_KEEP);
    return count;
}

// Prints with the arguments after fmt; rebuilds the register-saved argument list for
// PrintFormattedVa.
extern "C" s32 PrintFormatted(const char* fmt, ...)
{
    void* ap = (char*)__builtin_next_arg(fmt) - 56;
    return PrintFormattedVa(fmt, ap);
}

// Formats into dst (unbounded), terminates it and gives the length.
s32 FormatToStringVa(char* dst, const char* fmt, void* ap)
{
    OutputBufferStorage storage;
    InitStringOutputBuffer((OutputBuffer*)&storage, (u8*)dst, 0);
    s32 length = FormatToOutputBuffer((OutputBuffer*)&storage, fmt, ap);
    dst += length;
    *dst = 0;
    DestroyOutputBuffer((OutputBuffer*)&storage, OUTPUT_BUFFER_DESTROY_KEEP);
    return length;
}

// Formats the arguments after fmt into dst; rebuilds the register-saved argument list for
// FormatToStringVa.
s32 FormatToString(char* dst, const char* fmt, ...)
{
    void* ap = (char*)__builtin_next_arg(fmt) - 48;
    return FormatToStringVa(dst, fmt, ap);
}

// Formats into dst at most cap bytes long, always terminated. Gives the length, or -1 when the
// output did not fit.
s32 FormatToStringBoundedVa(char* dst, s32 cap, const char* fmt, void* ap)
{
    OutputBufferStorage storage;
    s32 length;

    InitStringOutputBuffer((OutputBuffer*)&storage, (u8*)dst, cap);
    length = FormatToOutputBuffer((OutputBuffer*)&storage, fmt, ap);
    if (length >= cap) {
        length = -1;
        dst[cap - 1] = 0;
    } else {
        dst[length] = 0;
    }
    DestroyOutputBuffer((OutputBuffer*)&storage, OUTPUT_BUFFER_DESTROY_KEEP);
    return length;
}

LINKER_REMNANT(func_001E20B0);

// Formats the arguments after fmt into dst, at most cap bytes; rebuilds the register-saved argument
// list for FormatToStringBoundedVa.
s32 FormatToStringBounded(char* dst, s32 cap, const char* fmt, ...)
{
    void* ap = (char*)__builtin_next_arg(fmt) - 40;
    return FormatToStringBoundedVa(dst, cap, fmt, ap);
}

LINKER_REMNANT(func_001E20F8);

// The length of a zero-terminated string (strlen).
extern "C" s32 GetStringLength(const char* s) { s32 length = 0; while (*(const FormatChar*)s) { s++; length++; } return length; }

// Copies src, including its terminator, to dst and gives dst.
void* CopyString(void* dst, const char* src)
{
    s32 length = GetStringLength(src);
    CopyMemory(dst, (void*)src, length + 1);
    return dst;
}

// Appends src to dst, including its terminator, and gives dst.
void* AppendString(void* dst, const char* src)
{
    s32 dstLength = GetStringLength((const char*)dst);
    s32 srcLength = GetStringLength(src);
    CopyMemory((u8*)dst + dstLength, (void*)src, srcLength + 1);
    return dst;
}

// Gives the first place ch occurs in s, or null.
char* FindCharInString(const char* s, s32 ch)
{
    while (*(const FormatChar*)s != 0) {
        if (*(const FormatChar*)s == ch) {
            return (char*)s;
        }
        s++;
    }
    return 0;
}

LINKER_REMNANT(func_001E2210);

#ifdef VERSION_EU
// PAL's own string functions, in place of UppercaseString: 16-bit strings (GetWideStringLength to
// AppendStringToWide), the character classes of a 16-bit character, and the upper-casing of a byte
// string read unsigned.

// Only in PAL: returns the length of a 16-bit zero-terminated string.
u32 GetWideStringLength(const u16* s)
{
    s32 length = 0;
    if (*s != 0) {
        do {
            s++;
            length++;
        } while (*s != 0);
    }
    return length;
}

// Only in PAL: copies the 16-bit zero-terminated string src to dst (its length and the terminator,
// two bytes each, by CopyMemory) and returns dst.
void* CopyWideString(void* dst, const u16* src)
{
    CopyMemory(dst, (void*)src, (GetWideStringLength(src) + 1) * sizeof(u16));
    return dst;
}

// Only in PAL: appends the second zero-terminated u16 string to the first (strcat) and returns the
// first.
u16* AppendWideString(u16* dst, u16* src)
{
    s32 dstLength = GetWideStringLength(dst);
    s32 srcLength = GetWideStringLength(src);
    CopyMemory(dst + dstLength, src, (srcLength + 1) * 2);
    return dst;
}

// Compares two zero-terminated u16 strings, returning the difference at the first unequal unit, or 0.
s32 CompareWideStrings(u16* a, u16* b)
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

// Copies the bytes of src into dst as halfwords up to its NUL, writes a 0 halfword after them and returns dst.
u16* CopyStringToWide(u16* dst, u8* src)
{
    u16* out = dst;
    if (*src != 0) {
        do {
            *out = *src;
            out++;
            src++;
        } while (*src != 0);
    }
    *out = 0;
    return dst;
}

// Only in PAL: appends a byte string to a 16-bit string (each byte widened), returns the destination.
u16* AppendStringToWide(u16* dst, const u8* src)
{
    u16* out = dst + GetWideStringLength(dst);
    if (*src != 0) {
        do {
            *out++ = *src++;
        } while (*src != 0);
    }
    *out = 0;
    return dst;
}

// The full-width (ideographic) space.
#define WIDE_IDEOGRAPHIC_SPACE 0x3000

// Only in PAL: whether a 16-bit character is a space: below 0x80 by the character class table's
// space flag (CHAR_CLASS_SPACE), otherwise only the ideographic space 0x3000.
s32 IsWideCharSpace(s32 wide)
{
    u16 c = (u16)wide;
    if (c < 0x80) {
        return g_charClassFlags[c] & CHAR_CLASS_SPACE;
    }
    return c == WIDE_IDEOGRAPHIC_SPACE;
}

// Only in PAL: whether a 16-bit character is a digit: below 0x80 by the character class table's
// digit flag (CHAR_CLASS_DIGIT), otherwise the full-width digits 0xFF10 to 0xFF19 (the code plus
// 0xF0 below 10).
u32 IsWideCharDigit(s32 wide)
{
    u16 c = (u16)wide;
    if (c < 0x80) {
        return g_charClassFlags[c] & CHAR_CLASS_DIGIT;
    }
    // c - 0xFF10 in 16 bits: below 10 for the full-width digits
    u16 digit = (u16)(c + 0xF0);
    return digit < 10;
}

// Only in PAL, in place of UppercaseString: upper-cases a zero-terminated byte string in place: a
// character the class table flags as lower case (CHAR_CLASS_LOWER) loses CHAR_CASE_OFFSET.
void UppercaseByteString(u8* s)
{
    while (*s != 0) {
        u8 c = *s;
        s32 upper = c - CHAR_CASE_OFFSET;
        if ((g_charClassFlags[c] & CHAR_CLASS_LOWER) == 0) {
            upper = c;
        }
        *s = upper;
        s++;
    }
}
#else
// Turns lower-case letters (as the character class table marks them) into upper case, in place.
void UppercaseString(char* text)
{
    while (*text != 0) {
        s32 ch = *text;
        s32 upper = ch;
        if (g_charClassFlags[ch] & CHAR_CLASS_LOWER) {
            upper = ch - CHAR_CASE_OFFSET;
        }
        *text = upper;
        text++;
    }
}
#endif

// Creates a system semaphore with the given initial and maximum counts and gives its id.
s32 CreateLockSemaphore(s32 initCount, s32 maxCount)
{
    SemaphoreParams params;

    FillMemory(&params, 0, sizeof(params));
    params.initCount = initCount;
    params.maxCount = maxCount;
    return NewSemaphore(&params);
}

LINKER_REMNANT(func_001E22B8);

// Sets up a lock with no holder and a binary semaphore.
void InitRecursiveLock(RecursiveLock* self)
{
    self->holder = RECURSIVE_LOCK_NO_HOLDER;
    self->sema = CreateLockSemaphore(1, 1);
}

// Takes the lock: a thread that already holds it just counts one more entry, any other waits on the
// semaphore and becomes the holder.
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

// Gives up one entry; the last one clears the holder and posts the semaphore.
void LeaveRecursiveLock(RecursiveLock* self)
{
    if (--self->count == 0) {
        self->holder = RECURSIVE_LOCK_NO_HOLDER;
        PostSemaphore(self->sema);
    }
}

LINKER_REMNANT(func_001E2390);

// The threads' priorities (a lower number runs first) and the render thread's stack size.
#define MAIN_THREAD_PRIORITY 4
#define RENDER_THREAD_PRIORITY 2
#define RENDER_THREAD_STACK_SIZE 0x20000

// Raises the calling thread to the main thread's priority, remembers it as the main thread, and
// creates (without starting) the render thread, which runs RunRenderThread.
void CreateRenderThread(void)
{
    ThreadParams params;

    g_mainAndRenderThreads.main = GetCurrentThreadId();
    SetThreadPriority(g_mainAndRenderThreads.main, MAIN_THREAD_PRIORITY);
    FillMemory(&params, 0, sizeof(params));
    params.stackSize = RENDER_THREAD_STACK_SIZE;
    params.stack = g_renderThreadStack;
    params.priority = RENDER_THREAD_PRIORITY;
    params.gp = g_globalPointer;
    params.entry = RunRenderThread;
    g_mainAndRenderThreads.render = MakeThread(&params);
}
