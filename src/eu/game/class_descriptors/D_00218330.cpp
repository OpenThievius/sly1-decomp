// SPDX-License-Identifier: CC0-1.0
// The framed element's table, with PAL's slot 8: US's SetCaptionTextAndSize is absent from PAL,
// whose element tables hold SetScreenElementWideText there.
void SetScreenElementWideText(ScreenElement* self, u16* s);
extern const ScreenElementMethods g_buttonHintElementMethods = {
    (ElementIntFn)InitScreenElement, (ElementFn)InitFramedElement, (ElementFn)UpdateScreenElementSlide, 0,
    0, (ElementFn)ResetScreenElement, 0, 0,
    (ElementTextFn)SetScreenElementWideText, (ElementFn)DrawElementWithFadedFrame, 0, (ElementTimeFn)GetScreenElementSlideInTime,
    (ElementTimeFn)GetScreenElementHoldTime, (ElementTimeFn)GetScreenElementSlideOutTime, (ElementFn)ShowScreenElement, (ElementFn)HideScreenElement,
    (ElementIntFn)SetScreenElementMode, (ElementClockFn)SetScreenElementClock, (ElementPairFn)AreScreenElementsTogether, 0,
};
