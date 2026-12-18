#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "token.hpp"
#include "config.hpp"

namespace Statistic
{
    struct Candidate
    {
        std::uint32_t id = 0;
        double score = 0.0;
    };

    namespace detail
    {
        inline std::vector<std::string> splitSentences(const std::string& text)
        {
            std::vector<std::string> out;
            std::string cur;
            for (char c : text)
            {
                if (c == '.' || c == '!' || c == '?' || c == '\n' || c == '\r')
                {
                    if (!cur.empty()) out.push_back(cur);
                    cur.clear();
                }
                else
                {
                    cur += c;
                }
            }
            if (!cur.empty()) out.push_back(cur);
            return out;
        }

        inline std::string lastSentence(const std::string& text)
        {
            const std::size_t p = text.find_last_of(".!?\n");
            return (p == std::string::npos) ? text : text.substr(p + 1);
        }

        inline void fillTopK(const std::unordered_map<std::uint32_t, std::uint32_t>& counter,
            std::vector<std::uint32_t>& ids,
            std::vector<std::uint32_t>& ps,
            const Config& conf)
        {
            std::vector<std::pair<std::uint32_t, std::uint32_t>> items(counter.begin(), counter.end());
            std::sort(items.begin(), items.end(),
                [](const auto& a, const auto& b)
                {
                    if (a.second != b.second) return a.second > b.second;
                    return a.first < b.first;
                });

            ids.assign(conf.k, 0);
            ps.assign(conf.k, 0);
            for (std::uint32_t i = 0; i < conf.k && i < items.size(); ++i)
            {
                ids[i] = items[i].first + 1; // 词表 ID 从 1 开始。
                ps[i] = items[i].second;
            }
        }
    }


    // 建库
    inline std::vector<Token> build(const std::vector<std::string>& docs,
        const Config& conf)
    {
        std::vector<Token> vocab;
        std::unordered_map<std::string, std::uint32_t> index;
        const std::unordered_set<std::string> ignores(conf.ignores.begin(), conf.ignores.end());

        
        for (const std::string& doc : docs)
        {
            std::unordered_set<std::uint32_t> seen;
            for (const std::string& sentence : detail::splitSentences(doc))
            {
                for (const std::string& w : tokenize(sentence))
                {
                    if (ignores.count(w)) continue;
                    auto it = index.find(w);
                    std::uint32_t id;
                    if (it == index.end())
                    {
                        id = static_cast<std::uint32_t>(vocab.size());
                        Token t{};
                        t.s = w;
                        vocab.push_back(std::move(t));
                        index.emplace(w, id);
                    }
                    else
                    {
                        id = it->second;
                    }

                    ++vocab[id].totcnt;
                    if (seen.insert(id).second) ++vocab[id].fcnt;
                }
            }
        }

        const std::size_t n = vocab.size();
        if (n == 0) return vocab;

        
        std::vector<std::uint32_t> order(n);
        std::iota(order.begin(), order.end(), 0u);
        std::sort(order.begin(), order.end(),
            [&](std::uint32_t a, std::uint32_t b) { return vocab[a].s < vocab[b].s; });

        std::vector<Token> sorted;
        sorted.reserve(n);
        for (std::size_t k = 0; k < n; ++k)
        {
            Token t = std::move(vocab[order[k]]);
            t.id = static_cast<std::uint32_t>(k + 1);
            sorted.push_back(std::move(t));
        }
        vocab.swap(sorted);

        index.clear();
        for (const Token& t : vocab) index.emplace(t.s, t.id - 1);

        
        std::vector<std::unordered_map<std::uint32_t, std::uint32_t>> fwd(n), bwd(n);
        for (const std::string& doc : docs)
        {
            for (const std::string& sentence : detail::splitSentences(doc))
            {
                std::vector<std::uint32_t> s;
                for (const std::string& w : tokenize(sentence))
                {
                    if (!ignores.count(w)) s.push_back(index.at(w));
                }

                for (std::uint32_t i = 0; i < s.size(); ++i)
                {
                    for (std::uint32_t step = 1; step <= conf.m; ++step)
                    {
                        if (i + step < s.size()) ++fwd[s[i]][s[i + step]];
                        if (i >= step) ++bwd[s[i]][s[i - step]];
                    }
                }
            }
        }

        for (std::size_t i = 0; i < n; ++i)
        {
            detail::fillTopK(fwd[i], vocab[i].pid, vocab[i].pfreq, conf);
            detail::fillTopK(bwd[i], vocab[i].rid, vocab[i].rfreq, conf);
        }

        return vocab;
    }

    
    // 预测
    inline std::vector<Candidate> predict(
        const std::string& input,
        const std::vector<Token>& vocab,
        const std::unordered_map<std::string, std::uint32_t>& index,
        const Config& conf,
        double decay = 0.5)
    {
        std::vector<Candidate> result;
        if (conf.k == 0) return result;

        std::vector<std::string> words = tokenize(detail::lastSentence(input));
        if (!input.empty() && !std::isspace(static_cast<unsigned char>(input.back())) && !words.empty())
        {
            words.pop_back();
        }
        if (words.empty())
        {
            return result;
        }

        std::unordered_map<std::uint32_t, double> score;
        const std::size_t take = std::min<std::size_t>(conf.m, words.size());

        for (std::size_t k = 0; k < take; ++k)
        {
            const std::string& w = words[words.size() - 1 - k];
            auto it = index.find(w);
            if (it == index.end()) continue;
            const Token& t = vocab[it->second];
            if (t.totcnt == 0) continue;

            const double weight = std::pow(decay, static_cast<double>(k));
            for (std::size_t c = 0; c < t.pid.size(); ++c)
            {
                if (t.pid[c] == 0) break;
                score[t.pid[c]] += weight * static_cast<double>(t.pfreq[c]) / t.totcnt;
            }
        }

        std::vector<std::pair<std::uint32_t, double>> ranked(score.begin(), score.end());
        std::sort(ranked.begin(), ranked.end(),
            [](const auto& a, const auto& b)
            {
                if (a.second != b.second) return a.second > b.second;
                return a.first < b.first;
            });

        const std::size_t k = std::min<std::size_t>(conf.k, ranked.size());
        result.reserve(k);
        for (std::size_t i = 0; i < k; ++i) result.push_back({ ranked[i].first, ranked[i].second });
        return result;
    }
}
