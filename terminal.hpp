// deprecated 
// to be reconstructed

#pragma once
#include <iostream>

#ifdef _WIN32
#include <windows.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

class Terminal {
#ifdef _WIN32
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD oldIn{}, oldOut{};
#else
    termios old{};
#endif

public:
    Terminal() {
#ifdef _WIN32
        GetConsoleMode(in, &oldIn);
        GetConsoleMode(out, &oldOut);
        SetConsoleMode(
            in,
            (oldIn & ~(ENABLE_LINE_INPUT |
                       ENABLE_ECHO_INPUT |
                       ENABLE_PROCESSED_INPUT))
            | ENABLE_VIRTUAL_TERMINAL_INPUT
        );
        SetConsoleMode(
            out,
            oldOut | ENABLE_VIRTUAL_TERMINAL_PROCESSING
        );
#else
        tcgetattr(STDIN_FILENO, &old);
        auto mode = old;
        mode.c_lflag &= ~(ICANON | ECHO | ISIG);
        mode.c_iflag &= ~(ICRNL | IXON);
        mode.c_cc[VMIN] = 1;
        mode.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &mode);
#endif
    }
    ~Terminal() {
#ifdef _WIN32
        SetConsoleMode(in, oldIn);
        SetConsoleMode(out, oldOut);
#else
        tcsetattr(STDIN_FILENO, TCSANOW, &old);
#endif
    }

    Terminal(const Terminal&) = delete;
    Terminal& operator=(const Terminal&) = delete;
};