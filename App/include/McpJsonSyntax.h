#pragma once

#include <string_view>

namespace NextStudio::Mcp
{
// JUCE's var decoder accepts a JSON prefix and several non-JSON extensions.
// Check the complete RFC 8259 grammar before handing an MCP frame to it.
class JsonSyntax
{
public:
    explicit JsonSyntax(std::string_view input) : remaining(input) {}

    bool complete()
    {
        if (!value(0))
            return false;
        whitespace();
        return remaining.empty();
    }

private:
    void whitespace() { remaining.remove_prefix(remaining.substr(0, remaining.find_first_not_of(" \t\r\n")).size()); }
    char peek() const { return remaining.empty() ? '\0' : remaining.front(); }
    bool take(std::string_view token)
    {
        if (remaining.substr(0, token.size()) != token)
            return false;
        remaining.remove_prefix(token.size());
        return true;
    }

    bool string()
    {
        if (!take("\""))
            return false;
        while (!remaining.empty())
        {
            if (take("\""))
                return true;
            if (take("\\"))
            {
                if (take("u"))
                {
                    const auto hex = remaining.substr(0, 4);
                    if (hex.size() != 4 || hex.find_first_not_of("0123456789abcdefABCDEF") != hex.npos)
                        return false;
                    remaining.remove_prefix(4);
                    continue;
                }
                if (std::string_view("\"\\/bfnrt").find(peek()) == remaining.npos)
                    return false;
            }
            else if (static_cast<unsigned char>(peek()) < 0x20)
                return false;
            remaining.remove_prefix(1);
        }
        return false;
    }

    bool digits()
    {
        const auto start = remaining.size();
        while (peek() >= '0' && peek() <= '9')
            remaining.remove_prefix(1);
        return remaining.size() != start;
    }

    bool number()
    {
        take("-");
        if (!take("0") && !digits())
            return false;
        if (take(".") && !digits())
            return false;
        if (!take("e") && !take("E"))
            return true;
        if (!take("+"))
            take("-");
        return digits();
    }

    bool value(unsigned depth)
    {
        whitespace();
        if (peek() == '"')
            return string();
        const bool object = peek() == '{';
        if (!object && peek() != '[')
            return take("true") || take("false") || take("null") || number();
        if (depth >= 128)
            return false;
        remaining.remove_prefix(1);
        const auto close = object ? "}" : "]";
        whitespace();
        if (take(close))
            return true;
        do
        {
            if (object)
            {
                whitespace();
                if (!string())
                    return false;
                whitespace();
                if (!take(":"))
                    return false;
            }
            if (!value(depth + 1))
                return false;
            whitespace();
        } while (take(","));
        return take(close);
    }

    std::string_view remaining;
};
} // namespace NextStudio::Mcp
