#include "psp_paths.h"

#ifdef BLIP_PSP
#include "ben_debug.h"

#include <unistd.h>
#include <string.h>
#include <errno.h>

namespace {
constexpr size_t PSP_APP_DIR_CAPACITY = 512;
}

bool pspInitializeWorkingDirectory(const char* executable)
{
    // This is a user-mode SDL application. Do not call sceKernelInitFileName():
    // it is declared by PSPSDK's InitForKernel header and is not a user-mode
    // import. SDL2main forwards the process arguments to SDL_main, so use the
    // executable path passed as argv[0].
    if (executable == NULL || executable[0] == '\0') {
        debug << "PSP paths: argv[0] did not contain an executable path\n";
        return false;
    }

    const size_t executableLength = strlen(executable);
    if (executableLength >= PSP_APP_DIR_CAPACITY) {
        debug << "PSP paths: argv[0] path is too long: " << executableLength << " bytes\n";
        return false;
    }

    char appDirectory[PSP_APP_DIR_CAPACITY];
    memcpy(appDirectory, executable, executableLength + 1);

    char* finalSlash = strrchr(appDirectory, '/');
    if (finalSlash == NULL) {
        debug << "PSP paths: argv[0] has no directory separator: " << executable << "\n";
        return false;
    }
    // Preserve the root slash for a path such as ms0:/EBOOT.PBP.
    if (finalSlash > appDirectory && finalSlash[-1] == ':') {
        finalSlash[1] = '\0';
    } else {
        *finalSlash = '\0';
    }

    debug << "PSP paths: executable=" << executable << "\n";
    debug << "PSP paths: setting working directory to " << appDirectory << "\n";

    // This is a deliberate chdir(), not a getcwd() probe: PSPSDK libcglue's
    // POSIX open() resolves relative paths against its internal __cwd. Ensure
    // that state is initialized from the real executable directory.
    errno = 0;
    const int result = ::chdir(appDirectory);
    const int savedErrno = errno;
    debug << "PSP paths: chdir returned " << result << ", errno=" << savedErrno << "\n";
    return result == 0;
}
#endif
