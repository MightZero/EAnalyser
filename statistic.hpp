#pragma once

#include "database.hpp"
#include "tokenizer.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// 停用词集合。main 从 data/.ignore 读出来后构造，传给 TUI，再由 TUI 传给 predict。
using StopWords = std::unordered_set<std::string>;

namespace stat_detail
{
    inline std::vector<std::string> split_sentences(const std::string& text)
    {
        std::vector<std::string> sentences;
        std::string current;
        for (char c : text)
        {
            if (c == '.' || c == '!' || c == '?' || c == '\n' || c == '\r')
            {
                if (!current.empty()) sentences.push_back(current);
                current.clear();
            }
            else
            {
                current += c;
            }
        }
        if (!current.empty()) sentences.push_back(current);
        return sentences;
    }

    inline std::vector<Token> build_tokens(const std::vector<std::string>& texts,
                                           const Settings& settings)
    {
        struct Stats
        {
            std::uint32_t total = 0;
            std::uint32_t files = 0;
        };

        std::map<std::string, Stats> words;

        for (const auto& text : texts)
        {
            std::unordered_set<std::string> seen;
            for (const auto& sentence : split_sentences(text))
            {
                for (const auto& word : tokenize(sentence))
                {
                    auto& stats = words[word];
                    ++stats.total;
                    if (seen.insert(word).second) ++stats.files;
                }
            }
        }

        std::vector<Token> tokens;
        tokens.reserve(words.size());

        std::unordered_map<std::string, std::uint32_t> index;
        index.reserve(words.size() * 2);

        std::uint32_t id = 0;
        for (const auto& [word, stats] : words)
        {
            index.emplace(word, id);
            tokens.push_back(Token{id, word, stats.total, stats.files});
            ++id;
        }

        if (settings.radius == 0 || settings.topK == 0) return tokens;


        std::vector<std::array<std::unordered_map<std::uint32_t, std::uint32_t>, 2>> counts(tokens.size());

        for (const auto& text : texts)
        {
            for (const auto& sentence : split_sentences(text))
            {
                std::vector<std::uint32_t> ids;
                ids.reserve(sentence.size() / 5);      // 英文平均 5 字节一个词，纯预估
                for (const auto& word : tokenize(sentence)) ids.push_back(index.at(word));

                for (std::size_t i = 0; i < ids.size(); ++i)
                {
                    const auto span = std::min<std::size_t>(settings.radius, ids.size() - 1 - i);
                    for (std::size_t distance = 1; distance <= span; ++distance)
                    {
                        ++counts[ids[i]][Following][ids[i + distance]];
                        ++counts[ids[i + distance]][Preceding][ids[i]];
                    }
                }
            }
        }

        for (auto& token : tokens)
        {
            for (const auto direction : {Following, Preceding})
            {
                auto& counter = counts[token.id][direction];
                auto& list = token.neighbors[direction];

                list.reserve(counter.size());
                for (const auto& [neighbor, count] : counter) list.push_back({neighbor, count});

                const auto size = std::min<std::size_t>(settings.topK, list.size());
                std::partial_sort(list.begin(), list.begin() + size, list.end(),
                                  [](const Neighbor& a, const Neighbor& b) {
                                      return a.count == b.count ? a.id < b.id : a.count > b.count;
                                  });
                list.resize(size);
            }
        }

        return tokens;
    }
}


inline Database build_database(const std::vector<std::string>& texts, Settings settings,
                               const StopWords& stopWords)
{
    (void)stopWords;
    return Database(settings, stat_detail::build_tokens(texts, settings));
}


inline std::vector<std::uint32_t> predict(std::string_view input, const Database& database,
                                          const StopWords& stopWords, double decay = 0.5)
{
    const auto settings = database.settings();
    if (settings.topK == 0) return {};

    auto words = tokenize(input);

    std::string prefix;
    if (!input.empty() && is_token_letter(input.back()))
    {
        prefix = std::move(words.back());
        words.pop_back();
    }

    std::unordered_map<std::uint32_t, double> scores;
    double weight = 1.0;
    std::uint32_t used = 0;

    for (auto word = words.rbegin(); word != words.rend() && used < settings.radius; ++word)
    {
        const Token* token = database.find(*word);
        if (!token) continue;

        const double total = token->totalCount ? static_cast<double>(token->totalCount) : 1.0;

        for (const auto& neighbor : token->neighbors[Following])
            scores[neighbor.id] += weight * neighbor.count / total;

        ++used;
        weight *= decay;
    }

    std::vector<std::uint32_t> ranked;
    ranked.reserve(scores.size());
    for (const auto& score : scores) ranked.push_back(score.first);

    std::sort(ranked.begin(), ranked.end(), [&scores](std::uint32_t a, std::uint32_t b) {
        const double sa = scores.at(a);
        const double sb = scores.at(b);
        return sa == sb ? a < b : sa > sb;
    });

    const auto& tokens = database.tokens();

    std::vector<std::uint32_t> result;
    for (const auto id : ranked)
    {
        if (!prefix.empty() && tokens[id].word.compare(0, prefix.size(), prefix) != 0) continue;
        if (stopWords.count(tokens[id].word)) continue;
        result.push_back(id);
        if (result.size() == settings.topK) break;
    }
    if (!result.empty()) return result;

    if (prefix.empty())
    {
        for (std::size_t i = 0; i < ranked.size() && i < settings.topK; ++i)
            result.push_back(ranked[i]);
        return result;
    }

    auto token = std::lower_bound(tokens.begin(), tokens.end(), prefix,
                                  [](const Token& t, const std::string& p) { return t.word < p; });
    for (; token != tokens.end() && result.size() < settings.topK; ++token)
    {
        if (token->word.compare(0, prefix.size(), prefix) != 0) break;
        result.push_back(token->id);
    }
    return result;
}

// 便捷重载：不想做停用词过滤时用这个（TUI 早期接通用）
inline std::vector<std::uint32_t> predict(std::string_view input, const Database& database)
{
    return predict(input, database, StopWords{});
}
