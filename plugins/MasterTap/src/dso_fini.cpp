// Runs static destructors when the MPC unloads the plugin. `zig c++ -shared` links no crtbeginS.o, which
// normally calls __cxa_finalize on dlclose; without it the destructors stay registered after the code is
// unmapped and the MPC app crashes when it exits (New Project on MPC 3.11).
#if defined(__linux__)
extern "C" {
extern void* __dso_handle __attribute__((visibility("hidden")));
void __cxa_finalize(void* dso);
}
__attribute__((destructor)) static void finalizeStatics() { __cxa_finalize(&__dso_handle); }
#endif
