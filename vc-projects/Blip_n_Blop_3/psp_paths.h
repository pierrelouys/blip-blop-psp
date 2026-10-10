#ifndef PSP_PATHS_H
#define PSP_PATHS_H

#ifdef BLIP_PSP
// Initialize libc's relative-path working directory to the directory containing
// EBOOT.PBP. Must run before any relative file access (configuration, saves,
// resources, etc.). Returns false if the argv[0] executable path cannot be resolved or
// the directory cannot be selected.
bool pspInitializeWorkingDirectory(const char* executablePath);
#endif

#endif
