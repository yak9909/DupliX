// DupliX 2 (Plan E): the lexer (from src/dxg5/dx5_lex.cpp). Newlines are spaces: a statement ends with `;`.
#include <cctype>
#include <cstring>

#include "dxg6/lang_ast.h"

namespace dx5 {

namespace {

bool IsWordChar(char c)
{
    return std::isalnum((unsigned char)c) || c == '_';
}

// The text of a comment without its marks and the spaces around it.
std::string Trim(const std::string& s, size_t first, size_t last)
{
    while (first < last && std::isspace((unsigned char)s[first])) ++first;
    while (last > first && std::isspace((unsigned char)s[last - 1])) --last;
    return s.substr(first, last - first);
}

}  // namespace

bool Lex(const std::string& s, std::vector<Token>* out, Diag* err)
{
    out->clear();
    int line = 1, col = 1;
    int lastNoteLine = 0;  // the line where the last comment standing on its own lines ends
    bool lineStart = true;
    std::string note;
    size_t i = 0;
    const size_t n = s.size();
    auto fail = [&](Pos p, const std::string& m) {
        if (err) *err = {p, m};
        return false;
    };
    auto adv = [&](size_t k) {
        for (size_t j = 0; j < k && i < n; j++, i++) {
            if (s[i] == '\n') {
                line++, col = 1;
                lineStart = true;
            } else {
                col++;
                if (s[i] != ' ' && s[i] != '\t' && s[i] != '\r') lineStart = false;
            }
        }
    };
    // a note goes to the next token when that token starts the line right after the comments
    auto push = [&](Token::Kind k, std::string t, Pos p, size_t len) {
        Token token{k, std::move(t), p, {p.line, p.col + (int)len}};
        if (lastNoteLine) {
            if (lineStart && p.line == lastNoteLine + 1) token.note = std::move(note);
            note.clear();
            lastNoteLine = 0;
        }
        out->push_back(std::move(token));
        adv(len);
    };
    // a comment standing on its own lines (only spaces before it on its line, nothing after it)
    auto addNote = [&](std::string text, int startLine, int endLine) {
        if (lastNoteLine && startLine == lastNoteLine + 1) note += '\n';
        else note.clear();
        note += text;
        lastNoteLine = endLine;
    };
    while (i < n) {
        const char c = s[i];
        const Pos p{line, col};
        if (c == '\n' || c == ' ' || c == '\t' || c == '\r') {
            adv(1);
            continue;
        }
        if (c == '/' && i + 1 < n && (s[i + 1] == '/' || s[i + 1] == '*')) {
            const bool own = lineStart;
            size_t e;  // the end of the comment
            std::string text;
            if (s[i + 1] == '/') {
                e = s.find('\n', i + 2);
                if (e == std::string::npos) e = n;
                text = Trim(s, i + 2, e);
            } else {
                const size_t close = s.find("*/", i + 2);
                if (close == std::string::npos) return fail(p, "unclosed /* comment");
                e = close + 2;
                text = Trim(s, i + 2, close);
            }
            adv(e - i);
            // a block comment followed by code on its line is not a note
            size_t k = i;
            while (k < n && (s[k] == ' ' || s[k] == '\t' || s[k] == '\r')) ++k;
            if (own && (k >= n || s[k] == '\n')) addNote(std::move(text), p.line, line);
            else if (lastNoteLine) note.clear(), lastNoteLine = 0;
            continue;
        }
        if (std::isdigit((unsigned char)c) || (c == '.' && i + 1 < n && std::isdigit((unsigned char)s[i + 1]))) {
            size_t j = i;
            if (c == '0' && j + 1 < n && (s[j + 1] == 'x' || s[j + 1] == 'X')) {
                j += 2;
                while (j < n && std::isxdigit((unsigned char)s[j])) j++;
            } else {
                while (j < n && std::isdigit((unsigned char)s[j])) j++;
                // one '.' with a digit after it (`2..3` is 2, `..`, 3)
                if (j + 1 < n && s[j] == '.' && std::isdigit((unsigned char)s[j + 1])) {
                    j++;
                    while (j < n && std::isdigit((unsigned char)s[j])) j++;
                }
                if (j < n && (s[j] == 'e' || s[j] == 'E')) {
                    size_t k = j + 1;
                    if (k < n && (s[k] == '+' || s[k] == '-')) k++;
                    if (k < n && std::isdigit((unsigned char)s[k])) {
                        j = k;
                        while (j < n && std::isdigit((unsigned char)s[j])) j++;
                    }
                }
            }
            push(Token::Num, s.substr(i, j - i), p, j - i);
            continue;
        }
        if (c == '"') {
            // a string on one line, no escapes: the tables of index_table and weighted_random (final review I4)
            size_t j = i + 1;
            while (j < n && s[j] != '"' && s[j] != '\n') j++;
            if (j >= n || s[j] != '"') return fail(p, "unclosed string");
            push(Token::Str, s.substr(i + 1, j - i - 1), p, j + 1 - i);
            continue;
        }
        if (std::isalpha((unsigned char)c) || c == '_') {
            size_t j = i;
            while (j < n && IsWordChar(s[j])) j++;
            push(Token::Ident, s.substr(i, j - i), p, j - i);
            continue;
        }
        if (c == '@' && i + 1 < n && (std::isalpha((unsigned char)s[i + 1]) || s[i + 1] == '_')) {
            // @name.name.0: the dotted name is one token (the parser splits the attribute from its members)
            push(Token::Op, "@", p, 1);
            const Pos q{line, col};
            size_t j = i;
            while (j < n && IsWordChar(s[j])) j++;
            while (j + 1 < n && s[j] == '.' && IsWordChar(s[j + 1])) {
                j++;
                while (j < n && IsWordChar(s[j])) j++;
            }
            push(Token::Ident, s.substr(i, j - i), q, j - i);
            continue;
        }
        static const char* ops[] = {"**", "==", "!=", "<=", ">=", "&&", "||", "|>", "..", "=>", "+", "-", "*", "/", "%", "<",
                                    ">",  "!",  "?",  ":",  "=",  "(",  ")",  "{",  "}",  "[",  "]",  ",",  ".",  ";",  "@"};
        bool found = false;
        for (const char* o : ops) {
            const size_t len = std::strlen(o);
            if (s.compare(i, len, o) == 0) {
                push(Token::Op, o, p, len);
                found = true;
                break;
            }
        }
        if (!found) return fail(p, std::string("unexpected character '") + c + "'");
    }
    if (lastNoteLine) note.clear();  // comments after the last statement belong to nothing
    Token end;
    end.pos = end.end = {line, col};
    out->push_back(std::move(end));
    return true;
}

}  // namespace dx5
