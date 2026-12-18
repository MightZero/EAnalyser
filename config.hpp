#pragma once
#include<string>
#include<filesystem>
#include<cstdint>
#include<stdexcept>
#include<vector>
#include<string_view>
#include"token.hpp"

namespace fs=std::filesystem;

struct Config
{
    static const uint32_t dbmagic=0xf9824435u;
    static const fs::path pdata;
    static const fs::path pconf;
    static const fs::path pignore;
    static const fs::path pdb;
    uint32_t m;
    uint32_t k;
    std::vector<std::string> ignores;
    static Config load_config(std::string_view strconf,std::string_view strignore)
    {
        std::string_view::iterator it=strconf.begin();
        auto g_u32=[&](std::string_view::iterator& p)->uint32_t
        {
            uint32_t ret=0;
            for(int i=0;i<4;++i)ret|=uint32_t(uint8_t(*p++))<<(i*8);
            return ret;
        };
        if(strconf.size()!=8)throw std::out_of_range("invalid config file");
        Config ret={};
        ret.m=g_u32(it);
        ret.k=g_u32(it);
        ret.ignores=tokenize(strignore);
        return ret;
    }
    static std::string str_config(Config conf)
    {
        std::string ret="";
        auto s_u32=[&](uint32_t x)
        {
            for(int i=0;i<4;++i)ret+=char((x>>(i*8))&0xff);
        };
        s_u32(conf.m);
        s_u32(conf.k);
        return ret;
    }
};

inline const fs::path Config::pdata="./data/";
inline const fs::path Config::pconf="./data/.config";
inline const fs::path Config::pignore="./data/.ignore";
inline const fs::path Config::pdb="./data/database.bin";