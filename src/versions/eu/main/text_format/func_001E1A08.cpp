// SPDX-License-Identifier: CC0-1.0
// PAL reads the %c argument as an unsigned byte (lbu where US has lb)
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
        s32 ch = *(u8*)TakeArgSlot(va);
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
            // Through locals: a direct store like the others compiles differently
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
