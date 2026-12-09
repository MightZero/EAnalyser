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

#include "tokenizer.hpp"

struct Token
{
    std::string word;
    std::uint32_t id = 0;
    std::uint32_t totalCount = 0;
    std::uint32_t fileCount = 0;
    std::vector<std::uint32_t> pTopKID;
    std::vector<std::uint32_t> pTopKP;
    std::vector<std::uint32_t> rTopKID;
    std::vector<std::uint32_t> rTopKP;
};

constexpr std::uint32_t INVALID_ID = 0xFFFFFFFFu;

namespace STATISTIC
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
            std::uint32_t K)
        {
            std::vector<std::pair<std::uint32_t, std::uint32_t>> items(counter.begin(), counter.end());
            std::sort(items.begin(), items.end(),
                [](const auto& a, const auto& b)
                {
                    if (a.second != b.second) return a.second > b.second;
                    return a.first < b.first;
                });

            ids.assign(K, INVALID_ID);
            ps.assign(K, 0);
            for (std::uint32_t i = 0; i < K && i < items.size(); ++i)
            {
                ids[i] = items[i].first;
                ps[i] = items[i].second;
            }
        }
    }


    // 建库
    inline std::vector<Token> build(const std::vector<std::string>& docs,
        std::uint32_t M,
        std::uint32_t K)
    {
        std::vector<Token> vocab;
        std::unordered_map<std::string, std::uint32_t> index;

        
        for (const std::string& doc : docs)
        {
            std::unordered_set<std::uint32_t> seen;
            for (const std::string& sentence : detail::splitSentences(doc))
            {
                for (const std::string& w : tokenize(sentence))
                {
                    auto it = index.find(w);
                    std::uint32_t id;
                    if (it == index.end())
                    {
                        id = static_cast<std::uint32_t>(vocab.size());
                        Token t;
                        t.word = w;
                        t.id = id;
                        vocab.push_back(std::move(t));
                        index.emplace(w, id);
                    }
                    else
                    {
                        id = it->second;
                    }

                    ++vocab[id].totalCount;
                    if (seen.insert(id).second) ++vocab[id].fileCount;
                }
            }
        }

        const std::size_t n = vocab.size();
        if (n == 0) return vocab;

        
        std::vector<std::uint32_t> order(n);
        std::iota(order.begin(), order.end(), 0u);
        std::sort(order.begin(), order.end(),
            [&](std::uint32_t a, std::uint32_t b) { return vocab[a].word < vocab[b].word; });

        std::vector<Token> sorted;
        sorted.reserve(n);
        std::vector<std::uint32_t> newId(n);
        for (std::size_t k = 0; k < n; ++k)
        {
            newId[order[k]] = static_cast<std::uint32_t>(k);
            Token t = std::move(vocab[order[k]]);
            t.id = static_cast<std::uint32_t>(k);
            sorted.push_back(std::move(t));
        }
        vocab.swap(sorted);

        index.clear();
        for (const Token& t : vocab) index.emplace(t.word, t.id);

        
        std::vector<std::unordered_map<std::uint32_t, std::uint32_t>> fwd(n), bwd(n);
        for (const std::string& doc : docs)
        {
            for (const std::string& sentence : detail::splitSentences(doc))
            {
                std::vector<std::uint32_t> s;
                for (const std::string& w : tokenize(sentence)) s.push_back(index.at(w));

                for (std::uint32_t i = 0; i < s.size(); ++i)
                {
                    for (std::uint32_t step = 1; step <= M; ++step)
                    {
                        if (i + step < s.size()) ++fwd[s[i]][s[i + step]];
                        if (i >= step) ++bwd[s[i]][s[i - step]];
                    }
                }
            }
        }

        for (std::size_t i = 0; i < n; ++i)
        {
            detail::fillTopK(fwd[i], vocab[i].pTopKID, vocab[i].pTopKP, K);
            detail::fillTopK(bwd[i], vocab[i].rTopKID, vocab[i].rTopKP, K);
        }

        return vocab;
    }

    
    // 预测
    inline std::vector<Candidate> predict(
        const std::string& input,
        const std::vector<Token>& vocab,
        const std::unordered_map<std::string, std::uint32_t>& index,
        std::uint32_t M,
        std::uint32_t K,
        double decay = 0.5)
    {
        std::vector<Candidate> result;
        if (K == 0) return result;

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
        const std::size_t take = std::min<std::size_t>(M, words.size());

        for (std::size_t k = 0; k < take; ++k)
        {
            const std::string& w = words[words.size() - 1 - k];
            auto it = index.find(w);
            if (it == index.end()) continue;
            const Token& t = vocab[it->second];
            if (t.totalCount == 0) continue;

            const double weight = std::pow(decay, static_cast<double>(k));
            for (std::size_t c = 0; c < t.pTopKID.size(); ++c)
            {
                if (t.pTopKID[c] == INVALID_ID) break;
                score[t.pTopKID[c]] += weight * static_cast<double>(t.pTopKP[c]) / t.totalCount;
            }
        }

        std::vector<std::pair<std::uint32_t, double>> ranked(score.begin(), score.end());
        std::sort(ranked.begin(), ranked.end(),
            [](const auto& a, const auto& b)
            {
                if (a.second != b.second) return a.second > b.second;
                return a.first < b.first;
            });

        const std::size_t k = std::min<std::size_t>(K, ranked.size());
        result.reserve(k);
        for (std::size_t i = 0; i < k; ++i) result.push_back({ ranked[i].first, ranked[i].second });
        return result;
    }
}
