#pragma once

#include "skin/SkinInternal.h"
#include <charconv>
#include <string_view>

namespace soluthm::skin::beatoraja {
// A reader for literal Lua tables. No Lua VM or expression evaluator is used.
class LuaSkinTable {
public:
    LuaSkinTable(std::wstring_view input, const Limits& limits, const std::string& path)
        : input_(input), limits_(limits), path_(path) {}

    bms::JsonValue read() {
        auto keyword = identifier();
        bms::JsonValue result;
        if (keyword == L"local") {
            const auto name = identifier();
            expect(L'=');
            result = table(0);
            take(L';');
            if (identifier() != L"return" || identifier() != name)
                fail("Expected return of the local table");
        } else if (keyword == L"return") {
            result = table(0);
        } else {
            fail("Expected a literal skin table (return or local)");
        }
        take(L';');
        skip();
        if (position_ != input_.size()) fail("Unexpected code after the skin table");
        return result;
    }

private:
    using Value = bms::JsonValue;
    using Type = Value::Type;

    [[noreturn]] void fail(const char* message, ErrorCode code = ErrorCode::InvalidJson) const {
        detail::fail(code, path_, "Lua table at character " + std::to_string(position_ + 1) + ": " + message);
    }
    static bool digit(wchar_t ch) { return ch >= L'0' && ch <= L'9'; }
    static bool letter(wchar_t ch) {
        return ch == L'_' || (ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z');
    }
    void skip() {
        for (;;) {
            while (position_ < input_.size() && iswspace(input_[position_])) ++position_;
            if (!input_.substr(position_).starts_with(L"--")) return;
            position_ += 2;
            if (input_.substr(position_).starts_with(L"[[")) {
                const auto end = input_.find(L"]]", position_ + 2);
                if (end == std::wstring_view::npos) fail("Unterminated block comment");
                position_ = end + 2;
            } else {
                const auto end = input_.find_first_of(L"\r\n", position_);
                position_ = end == std::wstring_view::npos ? input_.size() : end;
            }
        }
    }
    wchar_t peek() {
        skip();
        return position_ < input_.size() ? input_[position_] : L'\0';
    }
    bool take(wchar_t token) {
        if (peek() != token) return false;
        ++position_;
        return true;
    }
    void expect(wchar_t token) {
        if (!take(token)) fail("Expected table punctuation");
    }
    std::wstring_view identifier() {
        if (!letter(peek())) fail("Expected identifier");
        const auto start = position_++;
        while (position_ < input_.size() && (letter(input_[position_]) || digit(input_[position_]))) ++position_;
        return input_.substr(start, position_ - start);
    }
    std::wstring string() {
        const auto quote = peek();
        if (quote != L'\'' && quote != L'"') fail("Expected a quoted string");
        ++position_;
        std::wstring result;
        while (position_ < input_.size()) {
            auto ch = input_[position_++];
            if (ch == quote) return result;
            if (ch < 32) fail("Invalid control character in string");
            if (ch == L'\\') {
                if (position_ == input_.size()) break;
                ch = input_[position_++];
                switch (ch) {
                case L'\'': case L'"': case L'\\': break;
                case L'n': ch = L'\n'; break;
                case L'r': ch = L'\r'; break;
                case L't': ch = L'\t'; break;
                default: fail("Unsupported string escape");
                }
            }
            result += ch;
        }
        fail("Unterminated string");
    }
    void count(unsigned depth) {
        if (depth >= std::min(limits_.jsonDepth, 64u) || ++nodes_ > limits_.jsonNodes)
            fail("Table depth or value limit exceeded", ErrorCode::LimitExceeded);
    }
    Value value(unsigned depth) {
        const auto ch = peek();
        if (ch == L'{') return table(depth);
        count(depth);
        Value result;
        if (ch == L'\'' || ch == L'"') {
            result.type = Type::String;
            result.string = string();
        } else if (digit(ch) || ch == L'-' || ch == L'.') {
            const auto start = position_;
            while (position_ < input_.size() &&
                   (digit(input_[position_]) || std::wstring_view(L".eE+-").find(input_[position_]) != std::wstring_view::npos))
                ++position_;
            const auto number = detail::utf8(std::wstring(input_.substr(start, position_ - start)));
            const auto end = number.data() + number.size();
            const auto parsed = std::from_chars(number.data(), end, result.number);
            if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(result.number))
                fail("Expected a finite decimal number");
            result.type = Type::Number;
        } else if (letter(ch)) {
            const auto word = identifier();
            if (word == L"true" || word == L"false") {
                result.type = Type::Boolean;
                result.boolean = word == L"true";
            } else if (word != L"nil") {
                fail("Only literal values are supported (no function calls or variables)");
            }
        } else {
            fail("Expected a literal value");
        }
        return result;
    }
    Value table(unsigned depth) {
        count(depth);
        expect(L'{');
        Value result;
        result.type = Type::Array;
        while (!take(L'}')) {
            std::optional<std::wstring> key;
            if (take(L'[')) {
                key = string();
                expect(L']');
                expect(L'=');
            } else if (letter(peek())) {
                const auto start = position_;
                auto name = identifier();
                if (take(L'=')) key = std::wstring(name);
                else position_ = start;
            }
            auto item = value(depth + 1);
            if (key) {
                if (!result.array.empty()) fail("Mixed table keys are not supported");
                result.type = Type::Object;
                if (!result.object.emplace(std::move(*key), std::move(item)).second)
                    fail("Duplicate table key");
            } else {
                if (result.type == Type::Object) fail("Mixed table keys are not supported");
                result.array.push_back(std::move(item));
            }
            if (take(L'}')) break;
            if (!take(L',') && !take(L';')) fail("Expected a table field separator");
        }
        return result;
    }

    std::wstring_view input_;
    const Limits& limits_;
    const std::string& path_;
    std::size_t position_{}, nodes_{};
};
}
