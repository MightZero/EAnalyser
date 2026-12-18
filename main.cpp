#include"IO.hpp"
#include"database.hpp"
#include"statistic.hpp"
#include"terminal.hpp"
#include"config.hpp"
#include"token.hpp"
#include"TUI.hpp"
#include<iostream>

namespace fs=std::filesystem;

void build_db(Database& db,const Config& conf)
{
    std::vector<std::string> docs;
    for(auto file : fs::directory_iterator(Config::pdata))
        if(file.is_regular_file())
    {
        auto filename=file.path().filename();
        if(filename==".config"||filename==".ignore"||filename=="database.bin")continue;
        docs.push_back(FILE_IO::read(file.path()));
    }
    db.load(Statistic::build(docs,conf));
    FILE_IO::write(Config::pdb,db.get_seq());
}

bool load_db(Database& db)
{
    try 
    {
        std::string strdb=FILE_IO::read(Config::pdb);
        return db.load_seq(strdb);
    }
    catch(const std::exception& e)
    {
        return 1;
    }
}

int main(int argc,char** argv)
{
    try
    {
        std::cerr<<"LOADING CONFIG"<<std::endl;
        FILE_IO::create_if_missing(Config::pconf,Config::str_config({3,3}));
        FILE_IO::create_if_missing(Config::pignore,"");
        Config conf=Config::load_config(FILE_IO::read(Config::pconf),FILE_IO::read(Config::pignore));
        std::cerr<<"LOADING DATABASE"<<std::endl;
        Database db(conf);
        if(load_db(db))
        {
            std::cerr<<"Invalid or Broken Database"<<std::endl;
            std::cerr<<"Rebuilding database? (y/n): "<<std::endl;
            char c;
            std::cin>>c;
            if(c!='y'&&c!='Y')return 1;
            build_db(db,conf);
        }
        std::cerr<<"LOADING TERMINAL AND TUI"<<std::endl;
        Terminal terminal;
        TUI tui(db,conf);
        tui.run(terminal);
    }
    catch(const std::exception& e)
    {
        std::cerr<<"ERROR "<<e.what()<<std::endl;
        return 1;
    }
    return 0;
}