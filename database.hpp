#pragma once
#include"token.hpp"
#include"config.hpp"

class Database
{
    std::vector<Token> ds;
    Config& conf;
public:
    Database(Config& _conf):conf(_conf){}
    void load(std::vector<Token>&& v){ ds=std::move(v); } // 加载数据库
    bool load_seq(std::string strdb) // 从序列化字符串加载数据库
    {
        auto it=strdb.begin();
        auto g_u32=[&](std::string::iterator& p)->uint32_t
        {
            uint32_t ret;
            char* ptr=(char*)&ret;
            for(int i=0;i<4;++i)
            {
                if(p==strdb.end())throw std::runtime_error("invalid database");
                *ptr++=*p++;
            }
            return ret;
        };
        try
        {
            uint32_t magic=g_u32(it);
            uint32_t n=g_u32(it);
            uint32_t m=g_u32(it);
            uint32_t k=g_u32(it);
            if(magic!=Config::dbmagic||m!=conf.m||k!=conf.k)return 1;
            ds.assign(0,{});
            for(int i=0;i<n;++i)
            {
                Token token={};
                token.id=g_u32(it);
                token.totcnt=g_u32(it);
                token.fcnt=g_u32(it);
                uint32_t len=g_u32(it);
                std::string strtoken="";
                for(int j=0;j<len||j%4!=0;++j)
                {
                    if(it==strdb.end())return 1;
                    auto ch=*it++;
                    if(j<len)strtoken+=ch;
                }
                token.s=strtoken;
                for(int j=0;j<k;++j) token.pid.push_back(g_u32(it));
                for(int j=0;j<k;++j) token.pfreq.push_back(g_u32(it));
                for(int j=0;j<k;++j) token.rid.push_back(g_u32(it));
                for(int j=0;j<k;++j) token.rfreq.push_back(g_u32(it));
                ds.push_back(std::move(token));
            }
        }
        catch(const std::exception& e)
        {
            return 1;
        }
        return 0;
    }
    std::string get_seq() const// 数据库序列化
    {
        std::string ret="";
        auto s_u32=[&](uint32_t x)
        {
            char* ptr=(char*)&x;
            for(int i=0;i<4;++i)ret+=*ptr++;
        };
        s_u32(Config::dbmagic);
        s_u32(ds.size());
        s_u32(conf.m);
        s_u32(conf.k);
        for(const auto& token: ds)
        {
            s_u32(token.id);
            s_u32(token.totcnt);
            s_u32(token.fcnt);
            s_u32(token.s.size());
            ret+=token.s;
            while(ret.size()%4!=0)ret+='\0';
            for(int j=0;j<conf.k;++j) s_u32(token.pid[j]);
            for(int j=0;j<conf.k;++j) s_u32(token.pfreq[j]);
            for(int j=0;j<conf.k;++j) s_u32(token.rid[j]);
            for(int j=0;j<conf.k;++j) s_u32(token.rfreq[j]);
        }
        return ret;
    }
    uint32_t query_id(std::string s) const// 二分查找 ID
    {
        //binary search lower bound
        int left=0, right=ds.size()-1;
        while(left<right)
        {
            int mid=(left+right)/2;
            if(ds[mid].s<s)left=mid+1;
            else right=mid;
        }
        if(left>=ds.size()||ds[left].s!=s)return 0;
        return ds[left].id;
    }
    const Token& query_token(uint32_t id) const // 查询 Token
    {
        return ds[id-1];
    }
};