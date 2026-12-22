// peakmem.h: portable peak resident memory of the current process, in KiB (measurement only).
//   Linux: VmHWM from /proc/self/status (private to this address space; unlike ru_maxrss it is not
//          inherited across fork+exec from the parent runner).
//   Windows: PeakWorkingSetSize from GetProcessMemoryInfo.
//   macOS / other: ru_maxrss from getrusage (bytes on macOS).
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#if defined(_WIN32)
  #ifndef NOMINMAX
  #define NOMINMAX
  #endif
  #include <windows.h>
  #include <psapi.h>
  static long peak_mem_kb() { PROCESS_MEMORY_COUNTERS pmc; if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc)) return (long)(pmc.PeakWorkingSetSize / 1024); return -1; }
#elif defined(__linux__)
  static long peak_mem_kb() { long hwm = -1; FILE* fs = fopen("/proc/self/status", "r"); char ln[256];
      while (fs && fgets(ln, sizeof ln, fs)) if (!strncmp(ln, "VmHWM:", 6)) hwm = atol(ln + 6);
      if (fs) fclose(fs); return hwm; }
#else
  #include <sys/resource.h>
  static long peak_mem_kb() { struct rusage ru; getrusage(RUSAGE_SELF, &ru);
  #if defined(__APPLE__)
      return (long)(ru.ru_maxrss / 1024);
  #else
      return (long)ru.ru_maxrss;
  #endif
  }
#endif
