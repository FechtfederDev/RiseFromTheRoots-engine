// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include <cctype>
#include <cmath>
#include <functional>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace glslTest {
namespace {

    /// Depth of macros expanding into macros before the expansion is taken for a cycle
    constexpr unsigned MAX_EXPANSION_DEPTH = 32;

    enum class TokenKind
    {
        Identifier,
        Number,
        Punctuation
    };

    struct Token
    {
        TokenKind kind;
        std::string text;
    };

    bool isIdentifierStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
    bool isIdentifierChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
    bool isDigit(char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }

    /// The text without comments; a comment keeps its line breaks, so the lines of the preprocessor stay
    std::string stripComments(const std::string& source)
    {
        std::string out;
        out.reserve(source.size());
        size_t i = 0;
        while(i < source.size())
        {
            if(source.compare(i, 2, "//") == 0)
            {
                while(i < source.size() && source[i] != '\n')
                    i++;
            } else if(source.compare(i, 2, "/*") == 0)
            {
                const size_t end = source.find("*/", i + 2);
                if(end == std::string::npos)
                    throw std::runtime_error("GLSL: unterminated comment");
                for(size_t j = i; j < end; j++)
                {
                    if(source[j] == '\n')
                        out += '\n';
                }
                out += ' ';
                i = end + 2;
            } else
                out += source[i++];
        }
        return out;
    }

    std::vector<Token> tokenize(const std::string& text)
    {
        static const std::set<std::string> twoChars = {"==", "!=", "<=", ">=", "&&", "||", "++",
                                                       "--", "+=", "-=", "*=", "/=", "<<", ">>"};
        std::vector<Token> tokens;
        size_t i = 0;
        while(i < text.size())
        {
            const char c = text[i];
            if(std::isspace(static_cast<unsigned char>(c)))
                i++;
            else if(isIdentifierStart(c))
            {
                const size_t start = i;
                while(i < text.size() && isIdentifierChar(text[i]))
                    i++;
                tokens.push_back({TokenKind::Identifier, text.substr(start, i - start)});
            } else if(isDigit(c) || (c == '.' && i + 1 < text.size() && isDigit(text[i + 1])))
            {
                const size_t start = i;
                while(i < text.size() && (isDigit(text[i]) || text[i] == '.'))
                    i++;
                if(i < text.size() && (text[i] == 'e' || text[i] == 'E'))
                {
                    i++;
                    if(i < text.size() && (text[i] == '+' || text[i] == '-'))
                        i++;
                    while(i < text.size() && isDigit(text[i]))
                        i++;
                }
                if(i < text.size() && (text[i] == 'f' || text[i] == 'F' || text[i] == 'u' || text[i] == 'U'))
                    i++;
                tokens.push_back({TokenKind::Number, text.substr(start, i - start)});
            } else if(i + 1 < text.size() && twoChars.count(text.substr(i, 2)))
            {
                tokens.push_back({TokenKind::Punctuation, text.substr(i, 2)});
                i += 2;
            } else
            {
                tokens.push_back({TokenKind::Punctuation, std::string(1, c)});
                i++;
            }
        }
        return tokens;
    }

    /// Thrown when an expression is no constant (a function call, a variable); the declaration is then left out
    struct NotConstant : std::runtime_error
    {
        using std::runtime_error::runtime_error;
    };

    /// Constant expressions of the preprocessor and of initializers: numbers, names (through lookup), defined,
    /// unary !, - and +, * / %, + -, comparisons, == !=, && and ||, parentheses
    class Evaluator
    {
    public:
        using Lookup = std::function<double(const std::string& name, unsigned depth)>;
        using IsDefined = std::function<bool(const std::string& name)>;

        Evaluator(const std::vector<Token>& tokens, Lookup lookup, IsDefined isDefined, unsigned depth)
            : tokens_(tokens), lookup_(std::move(lookup)), isDefined_(std::move(isDefined)), depth_(depth)
        {}

        double evaluate()
        {
            const double value = logicalOr();
            if(pos_ != tokens_.size())
                throw NotConstant("GLSL: no constant expression at '" + tokens_[pos_].text + "'");
            return value;
        }

    private:
        bool accept(const char* punctuation)
        {
            if(pos_ < tokens_.size() && tokens_[pos_].kind == TokenKind::Punctuation
               && tokens_[pos_].text == punctuation)
            {
                pos_++;
                return true;
            }
            return false;
        }
        const Token& next()
        {
            if(pos_ >= tokens_.size())
                throw NotConstant("GLSL: expression ends early");
            return tokens_[pos_++];
        }

        double logicalOr()
        {
            double value = logicalAnd();
            while(accept("||"))
            {
                const double rhs = logicalAnd();
                value = (value != 0 || rhs != 0) ? 1 : 0;
            }
            return value;
        }
        double logicalAnd()
        {
            double value = equality();
            while(accept("&&"))
            {
                const double rhs = equality();
                value = (value != 0 && rhs != 0) ? 1 : 0;
            }
            return value;
        }
        double equality()
        {
            double value = relational();
            while(true)
            {
                if(accept("=="))
                    value = (value == relational()) ? 1 : 0;
                else if(accept("!="))
                    value = (value != relational()) ? 1 : 0;
                else
                    return value;
            }
        }
        double relational()
        {
            double value = additive();
            while(true)
            {
                if(accept("<="))
                    value = (value <= additive()) ? 1 : 0;
                else if(accept(">="))
                    value = (value >= additive()) ? 1 : 0;
                else if(accept("<"))
                    value = (value < additive()) ? 1 : 0;
                else if(accept(">"))
                    value = (value > additive()) ? 1 : 0;
                else
                    return value;
            }
        }
        double additive()
        {
            double value = multiplicative();
            while(true)
            {
                if(accept("+"))
                    value += multiplicative();
                else if(accept("-"))
                    value -= multiplicative();
                else
                    return value;
            }
        }
        double multiplicative()
        {
            double value = unary();
            while(true)
            {
                if(accept("*"))
                    value *= unary();
                else if(accept("/"))
                    value /= unary();
                else if(accept("%"))
                    value = std::fmod(value, unary());
                else
                    return value;
            }
        }
        double unary()
        {
            if(accept("!"))
                return unary() == 0 ? 1 : 0;
            if(accept("-"))
                return -unary();
            if(accept("+"))
                return unary();
            return primary();
        }
        double primary()
        {
            if(accept("("))
            {
                const double value = logicalOr();
                if(!accept(")"))
                    throw NotConstant("GLSL: missing ')'");
                return value;
            }
            const Token& token = next();
            if(token.kind == TokenKind::Number)
                return std::stod(token.text);
            if(token.kind != TokenKind::Identifier)
                throw NotConstant("GLSL: unexpected '" + token.text + "'");
            if(token.text == "defined" && isDefined_)
            {
                const bool parenthesized = accept("(");
                const Token& name = next();
                if(parenthesized && !accept(")"))
                    throw std::runtime_error("GLSL: missing ')' after defined");
                return isDefined_(name.text) ? 1 : 0;
            }
            if(token.text == "true" || token.text == "false")
                return token.text == "true" ? 1 : 0;
            return lookup_(token.text, depth_);
        }

        const std::vector<Token>& tokens_;
        Lookup lookup_;
        IsDefined isDefined_;
        unsigned depth_;
        size_t pos_ = 0;
    };

    /// A branch of #if ... #endif
    struct Branch
    {
        bool isParentActive;
        bool isActive;
        bool wasTaken;
        bool hasElse;
    };

    class Preprocessor
    {
    public:
        /// Tokens of the compiled text (macros expanded) and the macros at its end
        std::vector<Token> tokens;
        std::map<std::string, std::string> defines;
        unsigned version = 0;

        void run(const std::string& source)
        {
            std::istringstream lines(joinContinuedLines(stripComments(source)));
            std::string line;
            while(std::getline(lines, line))
            {
                const size_t first = line.find_first_not_of(" \t\r");
                if(first != std::string::npos && line[first] == '#')
                    directive(line.substr(first + 1));
                else if(isActive())
                    expandInto(tokenize(line), tokens, 0);
            }
            if(!branches_.empty())
                throw std::runtime_error("GLSL: #if without #endif");
        }

    private:
        /// A backslash at the end of a line continues it on the next one
        static std::string joinContinuedLines(const std::string& text)
        {
            std::string joined;
            joined.reserve(text.size());
            for(size_t i = 0; i < text.size(); i++)
            {
                if(text[i] == '\\' && i + 1 < text.size() && text[i + 1] == '\n')
                {
                    joined += ' ';
                    i++;
                } else
                    joined += text[i];
            }
            return joined;
        }

        bool isActive() const { return branches_.empty() || branches_.back().isActive; }

        double evaluate(const std::string& expression) const
        {
            const std::vector<Token> exprTokens = tokenize(expression);
            return evaluateTokens(exprTokens, 0) != 0 ? 1 : 0;
        }

        double evaluateTokens(const std::vector<Token>& exprTokens, unsigned depth) const
        {
            if(depth > MAX_EXPANSION_DEPTH)
                throw std::runtime_error("GLSL: macros expand into each other");
            // Names without a macro are 0 in the preprocessor
            const auto lookup = [this](const std::string& name, unsigned d) -> double {
                const auto it = defines.find(name);
                if(it == defines.end())
                    return 0;
                return evaluateTokens(tokenize(it->second), d + 1);
            };
            const auto isDefined = [this](const std::string& name) { return defines.count(name) > 0; };
            return Evaluator(exprTokens, lookup, isDefined, depth).evaluate();
        }

        void expandInto(const std::vector<Token>& in, std::vector<Token>& out, unsigned depth) const
        {
            if(depth > MAX_EXPANSION_DEPTH)
                throw std::runtime_error("GLSL: macros expand into each other");
            for(const Token& token : in)
            {
                const auto it = token.kind == TokenKind::Identifier ? defines.find(token.text) : defines.end();
                if(it == defines.end())
                    out.push_back(token);
                else
                    expandInto(tokenize(it->second), out, depth + 1);
            }
        }

        void directive(const std::string& text)
        {
            const std::vector<Token> words = tokenize(text);
            const std::string name = words.empty() ? "" : words[0].text;
            const size_t restStart = text.find(name) + name.size();
            const std::string rest = restStart <= text.size() ? text.substr(restStart) : "";
            if(name == "if" || name == "ifdef" || name == "ifndef")
            {
                const bool parentActive = isActive();
                bool value = false;
                if(parentActive)
                {
                    if(name == "if")
                        value = evaluate(rest) != 0;
                    else
                    {
                        if(words.size() != 2)
                            throw std::runtime_error("GLSL: #" + name + " needs one name");
                        value = defines.count(words[1].text) > 0;
                        if(name == "ifndef")
                            value = !value;
                    }
                }
                branches_.push_back({parentActive, value, value, false});
            } else if(name == "elif" || name == "else")
            {
                if(branches_.empty() || branches_.back().hasElse)
                    throw std::runtime_error("GLSL: #" + name + " without #if");
                Branch& branch = branches_.back();
                if(name == "else")
                {
                    branch.isActive = branch.isParentActive && !branch.wasTaken;
                    branch.hasElse = true;
                } else
                    branch.isActive = branch.isParentActive && !branch.wasTaken && evaluate(rest) != 0;
                branch.wasTaken = branch.wasTaken || branch.isActive;
            } else if(name == "endif")
            {
                if(branches_.empty())
                    throw std::runtime_error("GLSL: #endif without #if");
                branches_.pop_back();
            } else if(!isActive())
                return;
            else if(name == "define")
            {
                if(words.size() < 2 || words[1].kind != TokenKind::Identifier)
                    throw std::runtime_error("GLSL: #define needs a name");
                const size_t nameEnd = text.find(words[1].text, restStart) + words[1].text.size();
                if(nameEnd < text.size() && text[nameEnd] == '(')
                    throw std::runtime_error("GLSL: macro with parameters: " + words[1].text);
                const std::string value = text.substr(nameEnd);
                const size_t from = value.find_first_not_of(" \t\r");
                const size_t to = value.find_last_not_of(" \t\r");
                defines[words[1].text] = from == std::string::npos ? "" : value.substr(from, to - from + 1);
            } else if(name == "undef")
            {
                if(words.size() != 2)
                    throw std::runtime_error("GLSL: #undef needs one name");
                defines.erase(words[1].text);
            } else if(name == "version")
            {
                if(words.size() < 2 || words[1].kind != TokenKind::Number)
                    throw std::runtime_error("GLSL: #version needs a number");
                version = static_cast<unsigned>(std::stoul(words[1].text));
            } else if(name == "error")
                throw std::runtime_error("GLSL: #error" + rest);
            else if(name != "extension" && name != "pragma" && name != "line" && !name.empty())
                throw std::runtime_error("GLSL: unknown directive #" + name);
        }

        std::vector<Branch> branches_;
    };

    bool isQualifier(const std::string& word)
    {
        static const std::set<std::string> qualifiers = {"invariant", "centroid", "flat", "smooth",
                                                         "highp",     "mediump",  "lowp", "noperspective"};
        return qualifiers.count(word) > 0;
    }

    /// Declarations of one statement at file scope (ending with ';', without it)
    void declare(const std::vector<Token>& statement, Interface& result)
    {
        size_t i = 0;
        while(i < statement.size() && isQualifier(statement[i].text))
            i++;
        if(i >= statement.size())
            return;
        const std::string storage = statement[i].text;
        std::map<std::string, Variable>* variables = nullptr;
        if(storage == "uniform")
            variables = &result.uniforms;
        else if(storage == "attribute")
            variables = &result.attributes;
        else if(storage == "varying")
            variables = &result.varyings;
        else if(storage != "const")
            return;
        i++;
        while(i < statement.size() && isQualifier(statement[i].text))
            i++;
        if(i >= statement.size())
            throw std::runtime_error("GLSL: declaration without a type");
        const std::string type = statement[i++].text;
        const auto lookupConstant = [&result](const std::string& name, unsigned) -> double {
            const auto it = result.constants.find(name);
            if(it == result.constants.end())
                throw NotConstant("GLSL: no constant " + name);
            return it->second;
        };
        // Declarators: name, optional [size], optional = initializer, separated by commas
        while(i < statement.size())
        {
            if(statement[i].kind != TokenKind::Identifier)
                throw std::runtime_error("GLSL: declaration without a name at '" + statement[i].text + "'");
            const std::string name = statement[i++].text;
            Variable variable{type, 0};
            if(i < statement.size() && statement[i].text == "[")
            {
                std::vector<Token> size;
                for(i++; i < statement.size() && statement[i].text != "]"; i++)
                    size.push_back(statement[i]);
                i++;
                variable.count = static_cast<unsigned>(Evaluator(size, lookupConstant, nullptr, 0).evaluate());
            }
            std::vector<Token> initializer;
            if(i < statement.size() && statement[i].text == "=")
            {
                int parens = 0;
                for(i++; i < statement.size() && (parens > 0 || statement[i].text != ","); i++)
                {
                    if(statement[i].text == "(")
                        parens++;
                    else if(statement[i].text == ")")
                        parens--;
                    initializer.push_back(statement[i]);
                }
            }
            if(i < statement.size() && statement[i].text == ",")
                i++;
            if(variables)
                (*variables)[name] = variable;
            else if(!initializer.empty() && variable.count == 0)
            {
                try
                {
                    result.constants[name] = Evaluator(initializer, lookupConstant, nullptr, 0).evaluate();
                } catch(const NotConstant&)
                {
                    // A constant of a vector type or of a function: not a number
                }
            }
        }
    }

    /// Declarations and functions at file scope of the compiled tokens
    void collect(const std::vector<Token>& tokens, Interface& result)
    {
        std::vector<Token> statement;
        for(size_t i = 0; i < tokens.size(); i++)
        {
            const Token& token = tokens[i];
            if(token.kind == TokenKind::Identifier)
                result.identifiers.insert(token.text);
            if(token.text == ";")
            {
                declare(statement, result);
                statement.clear();
            } else if(token.text == "{")
            {
                // A function (name before its parameters) or a struct: skip its body
                for(size_t j = 0; j + 1 < statement.size(); j++)
                {
                    if(statement[j + 1].text == "(" && statement[j].kind == TokenKind::Identifier)
                    {
                        result.functions.insert(statement[j].text);
                        break;
                    }
                }
                const bool isStruct = !statement.empty() && statement[0].text == "struct";
                statement.clear();
                for(int depth = 1; depth > 0;)
                {
                    if(++i >= tokens.size())
                        throw std::runtime_error("GLSL: '{' without '}'");
                    if(tokens[i].kind == TokenKind::Identifier)
                        result.identifiers.insert(tokens[i].text);
                    if(tokens[i].text == "{")
                        depth++;
                    else if(tokens[i].text == "}")
                        depth--;
                }
                // (the name of a struct instance follows its body)
                if(isStruct)
                    statement.push_back({TokenKind::Identifier, "struct"});
            } else
                statement.push_back(token);
        }
        if(!statement.empty())
            throw std::runtime_error("GLSL: statement without ';' at the end");
    }

} // namespace

std::ostream& operator<<(std::ostream& out, const Variable& variable)
{
    out << variable.type;
    if(variable.count > 0)
        out << "[" << variable.count << "]";
    return out;
}

std::set<std::string> Interface::getUniformNames() const
{
    std::set<std::string> names;
    for(const auto& uniform : uniforms)
        names.insert(uniform.first);
    return names;
}

Interface parse(const std::string& source)
{
    Preprocessor preprocessor;
    preprocessor.run(source);
    Interface result;
    result.version = preprocessor.version;
    result.defines = preprocessor.defines;
    collect(preprocessor.tokens, result);
    return result;
}

std::set<std::string> getMissingFunctions(const Interface& program, const Interface& library)
{
    std::set<std::string> missing;
    for(const std::string& function : library.functions)
    {
        if(!program.functions.count(function))
            missing.insert(function);
    }
    return missing;
}

std::set<std::string> getLinkErrors(const Interface& vertex, const Interface& fragment)
{
    std::set<std::string> errors;
    for(const auto& varying : fragment.varyings)
    {
        const auto it = vertex.varyings.find(varying.first);
        if(it == vertex.varyings.end() || it->second != varying.second)
            errors.insert(varying.first);
    }
    for(const auto& uniform : fragment.uniforms)
    {
        const auto it = vertex.uniforms.find(uniform.first);
        if(it != vertex.uniforms.end() && it->second != uniform.second)
            errors.insert(uniform.first);
    }
    return errors;
}

} // namespace glslTest
