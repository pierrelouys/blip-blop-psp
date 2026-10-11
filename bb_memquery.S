.set noreorder
#include <pspimport.s>

/* SysMemUserForUser passive address-to-block query (not the invasive SDK free-memory probe). */
IMPORT_START "SysMemUserForUser",0x40010000
IMPORT_FUNC  "SysMemUserForUser",0x2A3E5280,sceKernelQueryMemoryInfo
