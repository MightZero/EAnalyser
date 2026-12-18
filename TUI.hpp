#pragma once
#include<cstdint>
#include<sstream>
#include<string>
#include<string_view>
#include<unordered_map>
#include<vector>
#include"database.hpp"
#include"statistic.hpp"
#include"terminal.hpp"

class TUI
{
    enum class Mode { Normal, Insert, Command };

    const Database& db;
    const Config& conf;

    std::string predict(const std::string& input) const
    {
        // 预测接口使用从零开始的下标，只收集当前上下文需要的词条。
        const auto words=tokenize(input);
        const std::size_t context=static_cast<std::size_t>(conf.m)+1;
        const std::size_t first=words.size()>context?words.size()-context:0;
        std::vector<Token> vocab;
        std::unordered_map<std::string,std::uint32_t> index;
        for(std::size_t i=first;i<words.size();++i)
        {
            const auto& word=words[i];
            if(index.count(word))continue;
            const auto id=db.query_id(word);
            if(!id)continue;
            index.emplace(word,static_cast<std::uint32_t>(vocab.size()));
            vocab.push_back(db.query_token(id));
        }

        std::string footer="- INSERT -";
        std::size_t rank=0;
        for(const auto& candidate:Statistic::predict(input,vocab,index,conf))
            footer+=" "+std::to_string(++rank)+". "+db.query_token(candidate.id).s;
        return footer;
    }

    std::vector<std::string> query(const std::string& command) const
    {
        std::istringstream args(command);
        std::string name,word,extra;
        if(!(args>>name>>word)||name!=":query"||(args>>extra))
            return {"Usage: :query <word>"};
        const auto words=tokenize(word);
        if(words.size()!=1||words.front().size()!=word.size())
            return {"Usage: :query <word>"};

        const auto id=db.query_id(words.front());
        if(!id)return {"Word not found: "+words.front()};

        const auto& token=db.query_token(id);
        std::vector<std::string> page={
            token.s,
            "Total Count: "+std::to_string(token.totcnt),
            "File Count: "+std::to_string(token.fcnt),
            "Top-K Words:"
        };
        std::size_t rank=0;
        for(std::size_t i=0;i<token.rid.size()&&token.rid[i];++i)
            page.push_back(std::to_string(++rank)+". *"+db.query_token(token.rid[i]).s+":"+std::to_string(token.rfreq[i]));
        for(std::size_t i=0;i<token.pid.size()&&token.pid[i];++i)
            page.push_back(std::to_string(++rank)+". "+db.query_token(token.pid[i]).s+"*:"+std::to_string(token.pfreq[i]));
        return page;
    }

    static std::vector<std::string> input_lines(const std::string& input,std::size_t width)
    {
        std::vector<std::string> lines(1);
        for(char ch:input+"_")
        {
            if(ch=='\n'||lines.back().size()==width)lines.emplace_back();
            if(ch!='\n')lines.back()+=ch;
        }
        return lines;
    }

    static void draw(const Terminal& terminal,Terminal::Size size,
        const std::vector<std::string>& page,std::string_view footer,bool show_end)
    {
        const std::size_t rows=size.rows>0?size.rows-1:0;
        const std::size_t columns=size.columns>0?size.columns:1;
        const std::size_t first=show_end&&page.size()>rows?page.size()-rows:0;
        std::string frame;
        for(std::size_t i=0;i<rows;++i)
        {
            frame+='~';
            if(first+i<page.size()&&columns>2)frame+=" "+page[first+i].substr(0,columns-2);
            frame+="\r\n";
        }
        frame+=footer.substr(0,columns);
        terminal.draw(frame);
    }

public:
    TUI(const Database& db,const Config& conf):db(db),conf(conf){}

    void run(Terminal& terminal) const
    {
        Mode mode=Mode::Normal;
        std::string input,command;
        std::vector<std::string> page={
            "Welcome to EAnalyser",
            "- <I> Input mode",
            "- <:> Command mode",
            "      :query <word> Query statistics",
            "- <ESC> Cancel/Exit"
        };

        for(;;)
        {
            const auto size=terminal.size();
            if(mode==Mode::Insert)
                draw(terminal,size,input_lines(input,size.columns>2?size.columns-2:1),predict(input),true);
            else
            {
                const std::size_t width=size.columns>2?size.columns-2:0;
                const std::size_t first=mode==Mode::Command&&command.size()>width?command.size()-width:0;
                //draw(terminal,size,"> "+command.substr(first),false);
                draw(terminal,size,page,"> "+command.substr(first),false);
            }

            const int key=terminal.read_key();
            if(key==EOF)return;
            if(key==27)
            {
                if(mode==Mode::Normal)return;
                if(mode==Mode::Command)command.clear();
                mode=Mode::Normal;
                continue;
            }
            if(mode==Mode::Normal)
            {
                if(key=='i'||key=='I')mode=Mode::Insert;
                else if(key==':')
                {
                    command=":";
                    mode=Mode::Command;
                }
                continue;
            }

            auto& buffer=mode==Mode::Insert?input:command;
            if(key==8||key==127)
            {
                if(buffer.size()>(mode==Mode::Insert?0u:1u))buffer.pop_back();
            }
            else if(key=='\r'||key=='\n')
            {
                if(mode==Mode::Insert)input+='\n';
                else
                {
                    page=query(command);
                    mode=Mode::Normal;
                }
            }
            else if(key>=32&&key<=126)buffer+=static_cast<char>(key);
        }
    }
};
