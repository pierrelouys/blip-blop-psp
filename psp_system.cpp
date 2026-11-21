#if defined(__PSP__)

#include "psp_system.h"

#include <pspkernel.h>
#include <psppower.h>
#include <pspdebug.h>
#include <psputility.h>
#include <string.h>

extern bool app_killed;

namespace {

//--------------------------------------------------------------------------
//  HOME button / exit callback
//--------------------------------------------------------------------------

int ExitCallback(int, int, void*) {
    app_killed = true;  // lets game.go() return and main() save + clean up
    // Safety net: if the game is stuck somewhere that never polls app_killed
    // (loading, etc.), leave anyway after 3 s.
    sceKernelDelayThread(3 * 1000 * 1000);
    sceKernelExitGame();
    return 0;
}

int CallbackThread(SceSize, void*) {
    int cbid = sceKernelCreateCallback("BBExitCallback", ExitCallback, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

//--------------------------------------------------------------------------
//  OSK
//--------------------------------------------------------------------------

const int kOskBuf = 64;
unsigned short g_oskIn[kOskBuf];
unsigned short g_oskOut[kOskBuf];
unsigned short g_oskDesc[kOskBuf];
SceUtilityOskData g_oskData;
SceUtilityOskParams g_oskParams;
bool g_oskActive = false;

}  // namespace

void PspSystemInit() {
    // Explicit 222/222/111 MHz (PLL/CPU/bus), so every run uses the same clocks.
    scePowerSetClockFrequency(222, 222, 111);
    int thid = sceKernelCreateThread("BBCallbackThread", CallbackThread, 0x11,
                                     0xFA0, PSP_THREAD_ATTR_USER, NULL);
    if (thid >= 0) sceKernelStartThread(thid, 0, NULL);
}

bool PspOskStart(const char* title) {
    if (g_oskActive) return true;

    memset(g_oskIn, 0, sizeof(g_oskIn));
    memset(g_oskOut, 0, sizeof(g_oskOut));
    memset(g_oskDesc, 0, sizeof(g_oskDesc));
    for (int i = 0; title && title[i] && i < kOskBuf - 1; i++)
        g_oskDesc[i] = (unsigned char)title[i];

    memset(&g_oskData, 0, sizeof(g_oskData));
    g_oskData.language = PSP_UTILITY_OSK_LANGUAGE_DEFAULT;
    g_oskData.lines = 1;
    g_oskData.unk_24 = 1;
    g_oskData.inputtype = PSP_UTILITY_OSK_INPUTTYPE_ALL;
    g_oskData.desc = g_oskDesc;
    g_oskData.intext = g_oskIn;
    g_oskData.outtextlength = kOskBuf;
    g_oskData.outtextlimit = 3;  // three-letter arcade-style name
    g_oskData.outtext = g_oskOut;

    memset(&g_oskParams, 0, sizeof(g_oskParams));
    g_oskParams.base.size = sizeof(g_oskParams);
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE,
                                &g_oskParams.base.language);
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_UNKNOWN,
                                &g_oskParams.base.buttonSwap);
    g_oskParams.base.graphicsThread = 17;
    g_oskParams.base.accessThread = 19;
    g_oskParams.base.fontThread = 18;
    g_oskParams.base.soundThread = 16;
    g_oskParams.datacount = 1;
    g_oskParams.data = &g_oskData;

    if (sceUtilityOskInitStart(&g_oskParams) < 0) return false;
    g_oskActive = true;
    return true;
}

bool PspOskActive() { return g_oskActive; }

void PspOskPump() {
    if (!g_oskActive) return;
    switch (sceUtilityOskGetStatus()) {
        case PSP_UTILITY_DIALOG_VISIBLE:
            sceUtilityOskUpdate(1);
            break;
        case PSP_UTILITY_DIALOG_QUIT:
            sceUtilityOskShutdownStart();
            break;
        case PSP_UTILITY_DIALOG_NONE:
            g_oskActive = false;
            break;
        default:
            break;
    }
}

bool PspOskGetResult(char* out, int maxLen) {
    if (g_oskData.result != PSP_UTILITY_OSK_RESULT_CHANGED) return false;
    int n = 0;
    for (int i = 0; i < kOskBuf && g_oskOut[i] && n < maxLen; i++) {
        unsigned short c = g_oskOut[i];
        if (c < 32 || c > 126) continue;  // font is ASCII only
        if (c >= 'a' && c <= 'z') c = (unsigned short)(c - 'a' + 'A');
        out[n++] = (char)c;
    }
    out[n] = '\0';
    return n > 0;
}

#endif
