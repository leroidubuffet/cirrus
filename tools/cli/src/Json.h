#pragma once

// Minimal JSON for flat objects: a writer for numbers and strings, and a reader for
// objects whose values are numbers or null (the golden value files).

#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace cirrus::cli
{
class JsonObject
{
public:
    /** Non-finite numbers become null ("no reading"), as in the golden value files. */
    JsonObject& number (const std::string& key, double value)
    {
        char buf[32] = "null";
        if (std::isfinite (value))
            std::snprintf (buf, sizeof (buf), "%.17g", value);
        fields_.emplace_back (key, buf);
        return *this;
    }

    JsonObject& integer (const std::string& key, long long value)
    {
        fields_.emplace_back (key, std::to_string (value));
        return *this;
    }

    JsonObject& boolean (const std::string& key, bool value)
    {
        fields_.emplace_back (key, value ? "true" : "false");
        return *this;
    }

    JsonObject& string (const std::string& key, const std::string& value)
    {
        std::string quoted = "\"";
        for (char c : value)
        {
            if (c == '"' || c == '\\')
                quoted += '\\';
            quoted += c;
        }
        fields_.emplace_back (key, quoted + "\"");
        return *this;
    }

    std::string str() const
    {
        std::string out = "{\n";
        for (std::size_t i = 0; i < fields_.size(); ++i)
            out += "  \"" + fields_[i].first + "\": " + fields_[i].second + (i + 1 < fields_.size() ? ",\n" : "\n");
        return out + "}\n";
    }

private:
    std::vector<std::pair<std::string, std::string>> fields_;
};
/** Reads {"key": number-or-null, ...}. null becomes std::nullopt ("no reading"). Throws on anything else. */
inline std::map<std::string, std::optional<double>> parseFlatNumbers (const std::string& text)
{
    std::map<std::string, std::optional<double>> out;
    std::size_t i = 0;
    const auto skipSpace = [&] { while (i < text.size() && std::isspace ((unsigned char) text[i])) ++i; };
    const auto expect = [&] (char c)
    {
        skipSpace();
        if (i >= text.size() || text[i] != c)
            throw std::runtime_error (std::string ("JSON: expected '") + c + "'");
        ++i;
    };

    expect ('{');
    skipSpace();
    if (i < text.size() && text[i] == '}')
        return out;
    for (;;)
    {
        expect ('"');
        const auto end = text.find ('"', i);
        if (end == std::string::npos)
            throw std::runtime_error ("JSON: unterminated key");
        const auto key = text.substr (i, end - i);
        i = end + 1;
        expect (':');
        skipSpace();
        if (text.compare (i, 4, "null") == 0)
        {
            out[key] = std::nullopt;
            i += 4;
        }
        else
        {
            std::size_t used = 0;
            out[key] = std::stod (text.substr (i), &used);
            i += used;
        }
        skipSpace();
        if (i < text.size() && text[i] == ',')
        {
            ++i;
            continue;
        }
        expect ('}');
        return out;
    }
}
} // namespace cirrus::cli
