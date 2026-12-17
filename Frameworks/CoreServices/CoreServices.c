#include "CoreServices.h"
#include <stdint.h>
#include <stddef.h>

double CoreServicesVersionNumber = 1226.0;
char CoreServicesVersionString[] = "@(#)PROGRAM:CoreServices  PROJECT:CoreServices-1226\n";

/* US-QWERTY virtual keycode -> ASCII translation for UCKeyTranslate (CarbonCore). */
static const uint8_t s_vk_lower[128] = {
    [0x00] = 'a', [0x01] = 's', [0x02] = 'd', [0x03] = 'f', [0x04] = 'h',
    [0x05] = 'g', [0x06] = 'z', [0x07] = 'x', [0x08] = 'c', [0x09] = 'v',
    [0x0B] = 'b', [0x0C] = 'q', [0x0D] = 'w', [0x0E] = 'e', [0x0F] = 'r',
    [0x10] = 'y', [0x11] = 't', [0x12] = '1', [0x13] = '2', [0x14] = '3',
    [0x15] = '4', [0x16] = '6', [0x17] = '5', [0x18] = '=', [0x19] = '9',
    [0x1A] = '7', [0x1B] = '-', [0x1C] = '8', [0x1D] = '0', [0x1E] = ']',
    [0x1F] = 'o', [0x20] = 'u', [0x21] = '[', [0x22] = 'i', [0x23] = 'p',
    [0x24] = '\r',[0x25] = 'l', [0x26] = 'j', [0x27] = '\'',[0x28] = 'k',
    [0x29] = ';', [0x2A] = '\\',[0x2B] = ',', [0x2C] = '/', [0x2D] = 'n',
    [0x2E] = 'm', [0x2F] = '.', [0x30] = '\t',[0x31] = ' ', [0x32] = '`',
    [0x33] = 0x7F,[0x35] = 0x1B,[0x4C] = '\r'
};

static const uint8_t s_vk_upper[128] = {
    [0x00] = 'A', [0x01] = 'S', [0x02] = 'D', [0x03] = 'F', [0x04] = 'H',
    [0x05] = 'G', [0x06] = 'Z', [0x07] = 'X', [0x08] = 'C', [0x09] = 'V',
    [0x0B] = 'B', [0x0C] = 'Q', [0x0D] = 'W', [0x0E] = 'E', [0x0F] = 'R',
    [0x10] = 'Y', [0x11] = 'T', [0x12] = '!', [0x13] = '@', [0x14] = '#',
    [0x15] = '$', [0x16] = '^', [0x17] = '%', [0x18] = '+', [0x19] = '(',
    [0x1A] = '&', [0x1B] = '_', [0x1C] = '*', [0x1D] = ')', [0x1E] = '}',
    [0x1F] = 'O', [0x20] = 'U', [0x21] = '{', [0x22] = 'I', [0x23] = 'P',
    [0x24] = '\r',[0x25] = 'L', [0x26] = 'J', [0x27] = '"', [0x28] = 'K',
    [0x29] = ':', [0x2A] = '|', [0x2B] = '<', [0x2C] = '?', [0x2D] = 'N',
    [0x2E] = 'M', [0x2F] = '>', [0x30] = '\t',[0x31] = ' ', [0x32] = '~',
    [0x33] = 0x7F,[0x35] = 0x1B,[0x4C] = '\r'
};

int32_t UCKeyTranslate(const void *keyLayoutPtr,
                       uint16_t virtualKeyCode,
                       uint16_t keyAction,
                       uint32_t modifierKeyState,
                       uint32_t keyboardType,
                       uint32_t keyTranslateOptions,
                       uint32_t *deadKeyState,
                       unsigned long maxStringLength,
                       unsigned long *actualStringLength,
                       uint16_t *unicodeString)
{
    (void)keyLayoutPtr;
    (void)keyAction;
    (void)keyboardType;
    (void)keyTranslateOptions;
    if (deadKeyState != NULL)
        *deadKeyState = 0;
    if (actualStringLength != NULL)
        *actualStringLength = 0;
    if (virtualKeyCode >= 128 || maxStringLength == 0 || unicodeString == NULL)
        return 0;

    /* modifierKeyState is (Carbon modifiers >> 8): shiftKey=0x02, alphaLock=0x04, controlKey=0x10 */
    int shift = (modifierKeyState & 0x02) != 0;
    int caps  = (modifierKeyState & 0x04) != 0;
    int ctrl  = (modifierKeyState & 0x10) != 0;
    uint8_t ch = shift ? s_vk_upper[virtualKeyCode] : s_vk_lower[virtualKeyCode];
    if (ch == 0)
        return 0;
    if (caps && ch >= 'a' && ch <= 'z')
        ch = (uint8_t)(ch - 'a' + 'A');
    if (ctrl) {
        if (ch >= 'a' && ch <= 'z')
            ch = (uint8_t)(ch - 'a' + 1);
        else if (ch >= 'A' && ch <= 'Z')
            ch = (uint8_t)(ch - 'A' + 1);
    }
    unicodeString[0] = (uint16_t)ch;
    if (actualStringLength != NULL)
        *actualStringLength = 1;
    return 0;
}

