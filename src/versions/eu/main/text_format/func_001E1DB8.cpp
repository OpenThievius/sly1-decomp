// SPDX-License-Identifier: CC0-1.0
// PAL reads the format string as unsigned bytes (lbu).
// The core of the formatted output: copies the plain text between conversions to the sink and
// handles each '%' conversion with ParseFormatSpec and FormatConversionArg, stopping if the sink
// fills; then flushes the sink and gives back the character count.
s32 FormatToOutputBuffer(OutputBuffer* sink, const char* fmt, void* args)
{
    FormatFrame frame;
    const u8* cursor = (const u8*)fmt;

    frame.va = args;
    if (*cursor != 0) {
        do {
            // Copy the text up to the next '%' (or the end), then format that conversion
            char* percent = FindCharInString((const char*)cursor, '%');
            s32 textLength = (s32)percent - (s32)cursor;
            if (percent == 0) {
                textLength = GetStringLength((const char*)cursor);
                percent = (char*)cursor + textLength;
            }
            if (textLength != 0) {
                if (AppendToOutputBuffer(sink, (void*)cursor, textLength) < textLength) {
                    break;
                }
                cursor = (const u8*)percent;
            }
            if (*cursor == '%') {
                s32 specLength = ParseFormatSpec((s8*)cursor, &frame.spec, (s32**)&frame.va);
                FormatConversionArg(&frame.spec, sink, (u8**)&frame.va, (const char*)cursor, specLength);
                cursor = cursor + specLength;
            }
        } while (*cursor != 0);
    }
    FlushOutputBuffer(sink);
    return sink->count;
}
