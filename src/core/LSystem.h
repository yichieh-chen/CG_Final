#pragma once

#include <map>
#include <string>

// Rewriting system: every step replaces all symbols at once. Symbols without a rule are copied.
struct LSystem {
    std::string axiom;
    std::map<char, std::string> rules;

    std::string expand(int steps) const
    {
        std::string current = axiom;
        for (int i = 0; i < steps; ++i) {
            std::string next;
            for (char symbol : current) {
                const auto rule = rules.find(symbol);
                if (rule == rules.end())
                    next += symbol;
                else
                    next += rule->second;
            }
            current = std::move(next);
        }
        return current;
    }
};
