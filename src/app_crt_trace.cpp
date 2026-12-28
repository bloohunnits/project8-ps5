/*
 * ps5-native-app-boilerplate - Native application startup.
 * Copyright (C) 2026 BlackBearReloaded
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Sets the IEEE floating-point state, initializes the platform runtime, runs
 * static constructors and main, and hands normal process termination back to
 * the platform runtime.
 */

#include <cstddef>
#include <cstdint>

using Destructor = void (*)();
using Initializer = void (*)();

extern "C"
{
    void _init_env(void *process_parameters);
    void ps5_fp_ieee(void);
    int atexit(Destructor callback);
    [[noreturn]] void exit(int status);
    int application_main(int argc, char **argv, char **envp) __asm__("main");

    extern Initializer __preinit_array_start[] __attribute__((weak));
    extern Initializer __preinit_array_end[] __attribute__((weak));
    extern Initializer __init_array_start[] __attribute__((weak));
    extern Initializer __init_array_end[] __attribute__((weak));
    extern Initializer __fini_array_start[] __attribute__((weak));
    extern Initializer __fini_array_end[] __attribute__((weak));
}

#include <fcntl.h>
#include <signal.h>
#include <sys/ucontext.h>
#include <unistd.h>
extern "C" char __executable_start[] __attribute__((visibility("hidden")));
static int crash_fd = -1;          /* opened only when the app crashes: no file is touched during a normal start */
static std::uintptr_t start_step;  /* the initializer that runs now, 0 once main has begun */

/* Crash report that needs neither malloc nor stdio. */
namespace
{
void put_hex(char *&out, std::uintptr_t value) noexcept
{
    *out++ = '0';
    *out++ = 'x';
    bool started = false;
    for (int shift = 60; shift >= 0; shift -= 4)
    {
        const int digit = static_cast<int>(value >> shift & 15);
        if (digit != 0 || started || shift == 0)
        {
            started = true;
            *out++ = "0123456789abcdef"[digit];
        }
    }
}

void trace(const char *what, std::uintptr_t value) noexcept
{
    char line[96];
    char *out = line;
    while (*what != 0)
        *out++ = *what++;
    *out++ = ' ';
    put_hex(out, value);
    *out++ = '\n';
    if (crash_fd >= 0)
        (void)write(crash_fd, line, static_cast<std::size_t>(out - line));
}

/* Addresses inside the app are printed as offsets into build/pie.elf. */
void on_crash(int number, siginfo_t *info, void *context)
{
    const auto base = reinterpret_cast<std::uintptr_t>(__executable_start);
    const mcontext_t &m = static_cast<ucontext_t *>(context)->uc_mcontext;
    crash_fd = open("/app0/trace.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    trace("CRASH signal", static_cast<std::uintptr_t>(number));
    trace("  start step", start_step);
    trace("  address", reinterpret_cast<std::uintptr_t>(info->si_addr));
    trace("  code", static_cast<std::uintptr_t>(m.mc_rip) - base);
    const auto *stack = reinterpret_cast<const std::uintptr_t *>(m.mc_rsp);
    for (int i = 0, shown = 0; i < 1200 && shown < 40; i++)
        if (stack[i] > base && stack[i] - base < P8_TEXT_END)
        {
            trace("  stack", stack[i] - base);
            shown++;
        }
    struct sigaction standard = {}; /* let the console end the app */
    standard.sa_handler = SIG_DFL;
    (void)sigaction(number, &standard, nullptr);
}
} // namespace

namespace
{
void run_forward(Initializer *first, Initializer *last) noexcept
{
    if (first == nullptr || last == nullptr)
        return;
    while (first != last)
    {
        start_step = reinterpret_cast<std::uintptr_t>(*first) - reinterpret_cast<std::uintptr_t>(__executable_start);
        (*first++)();
    }
}

void run_reverse(Initializer *first, Initializer *last) noexcept
{
    if (first == nullptr || last == nullptr)
        return;
    while (last != first)
        (*--last)();
}
} // namespace

extern "C" __attribute__((weak)) void catchReturnFromMain(int status)
{
    (void)status;
}

extern "C" void _init()
{
    run_forward(__preinit_array_start, __preinit_array_end);
    run_forward(__init_array_start, __init_array_end);
}

extern "C" void _fini()
{
    run_reverse(__fini_array_start, __fini_array_end);
}

extern "C" [[noreturn]] __attribute__((visibility("default"))) void
_start(void *process_parameters, Destructor loader_teardown)
{
    const int argc = *static_cast<const int *>(process_parameters);
    auto *parameters = static_cast<std::uint8_t *>(process_parameters);
    auto **argv = reinterpret_cast<char **>(parameters + sizeof(std::uint64_t));

    /* The console starts a title with flush-to-zero and denormals-are-zero
     * on; the code linked here expects the IEEE state (PS5 platform, fp.h). */
    struct sigaction action = {};
    action.sa_sigaction = on_crash;
    action.sa_flags = SA_SIGINFO;
    const int numbers[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGSYS};
    for (const int number : numbers)
        (void)sigaction(number, &action, nullptr);
    ps5_fp_ieee();
    _init_env(process_parameters);
    if (loader_teardown != nullptr)
        (void)atexit(loader_teardown);
    (void)atexit(_fini);
    _init();
    start_step = 0;
    const int status = application_main(argc, argv, nullptr);
    catchReturnFromMain(status);
    exit(status);
}
