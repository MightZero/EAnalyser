#pragma once
#include<cstdio>
#include<iostream>
#include<stdexcept>
#include<string_view>

#ifdef _WIN32
#include<windows.h>
#else
#include<cerrno>
#include<sys/ioctl.h>
#include<termios.h>
#include<unistd.h>
#endif

class Terminal
{
#ifdef _WIN32
    HANDLE in=GetStdHandle(STD_INPUT_HANDLE);
    HANDLE out=GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD old_in{},old_out{};
#else
    termios old{};
#endif
    bool active=false;
public:
    struct Size
    {
        int columns;
        int rows;
    };

    Terminal()
    {
#ifdef _WIN32
        const DWORD input_flags=ENABLE_LINE_INPUT|ENABLE_ECHO_INPUT|ENABLE_PROCESSED_INPUT;
        const DWORD output_flags=ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING;
        if(!GetConsoleMode(in,&old_in)||!GetConsoleMode(out,&old_out)||
            !SetConsoleMode(in,(old_in&~input_flags)|ENABLE_VIRTUAL_TERMINAL_INPUT))
            throw std::runtime_error("Cannot set terminal input mode");
        if(!SetConsoleMode(out,old_out|output_flags))
        {
            SetConsoleMode(in,old_in);
            throw std::runtime_error("Cannot set terminal output mode");
        }
#else
        if(tcgetattr(STDIN_FILENO,&old)==-1)
            throw std::runtime_error("Cannot get terminal mode");
        auto mode=old;
        mode.c_lflag&=~(ICANON|ECHO|ISIG);
        mode.c_iflag&=~(ICRNL|IXON);
        mode.c_cc[VMIN]=1;
        mode.c_cc[VTIME]=0;
        if(tcsetattr(STDIN_FILENO,TCSANOW,&mode)==-1)
            throw std::runtime_error("Cannot set terminal mode");
#endif
        active=true;
    }

    ~Terminal(){ restore(); }
    Terminal(const Terminal&)=delete;
    Terminal& operator=(const Terminal&)=delete;

    void restore() noexcept
    {
        if(!active)return;
#ifdef _WIN32
        const bool input_restored=SetConsoleMode(in,old_in);
        const bool output_restored=SetConsoleMode(out,old_out);
        active=!(input_restored&&output_restored);
#else
        active=tcsetattr(STDIN_FILENO,TCSANOW,&old)==-1;
#endif
    }

    int read_key() const // 读取一个字节，特殊键可能产生多个字节
    {
        unsigned char key;
#ifdef _WIN32
        DWORD count;
        return ReadFile(in,&key,1,&count,nullptr)&&count==1?key:EOF;
#else
        ssize_t count;
        do
        {
            count=read(STDIN_FILENO,&key,1);
        }while(count==-1&&errno==EINTR);
        return count==1?key:EOF;
#endif
    }

    Size size() const
    {
#ifdef _WIN32
        CONSOLE_SCREEN_BUFFER_INFO info;
        if(!GetConsoleScreenBufferInfo(out,&info))
            throw std::runtime_error("Cannot get terminal size");
        const auto& window=info.srWindow;
        return {window.Right-window.Left+1,window.Bottom-window.Top+1};
#else
        winsize window;
        if(ioctl(STDOUT_FILENO,TIOCGWINSZ,&window)==-1)
            throw std::runtime_error("Cannot get terminal size");
        return {window.ws_col,window.ws_row};
#endif
    }

    void draw(std::string_view content) const
    {
        std::cout<<"\x1b[2J\x1b[H"<<content<<std::flush;
    }
};
