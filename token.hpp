#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct Token
{
    uint32_t id,totcnt,fcnt;
    std::string s;
    std::vector<uint32_t> pid,pfreq,rid,rfreq;
};

inline std::vector<std::string> tokenize(std::string_view text) // 将输入原始字符串切分为 Token
{
    std::vector<std::string> tokens{};
    std::string word="";
    for(char ch:text)
    {
        if (ch>='a'&&ch<='z') word.push_back(ch);
        else if(ch>='A'&&ch<='Z') word.push_back(static_cast<char>(ch - 'A' + 'a'));
        else if (!word.empty())tokens.push_back(std::move(word)),word.clear();
    }
    if (!word.empty()) tokens.push_back(std::move(word));
    return tokens;
}
