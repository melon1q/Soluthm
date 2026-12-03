#pragma once

#include "skin/SkinInternal.h"
#include <algorithm>
#include <charconv>
#include <functional>
#include <string_view>

namespace soluthm::skin::beatoraja {
struct LuaTableNode;
using LuaNode = std::shared_ptr<LuaTableNode>;
using LuaKey = std::variant<std::wstring, std::size_t>;
struct LuaTableNode {
    bms::JsonValue literal;
    std::map<std::wstring, LuaNode> fields;
    std::vector<LuaNode> items;
    LuaNode base;
    std::vector<LuaKey> access;
    std::shared_ptr<const std::filesystem::path> file;
    std::size_t position{};
    unsigned height{1};
    bool config{};
};

// Reads a bounded data grammar with lexical locals and explicit module references.
class LuaSkinTable {
public:
    using Require = std::function<LuaNode(std::wstring_view)>;
    LuaSkinTable(std::wstring_view input, const Limits& limits, const std::string& path,
                 std::shared_ptr<const std::filesystem::path> file, std::size_t& nodes, Require require)
        : input_(input), limits_(limits), path_(path), file_(std::move(file)), nodes_(nodes), require_(std::move(require)) {}

    LuaNode read() {
        auto keyword = identifier();
        while (keyword == L"local") {
            const auto name = identifier();
            if (name == L"skin_config" || name == L"require") fail("Reserved name in local declaration");
            expect(L'=');
            auto initial = value(0);
            if (!locals_.emplace(name, std::move(initial)).second) fail("Duplicate local declaration");
            take(L';');
            keyword = identifier();
        }
        if (keyword != L"return") fail("Expected return of a declarative skin value");
        auto result = value(0);
        take(L';');
        skip();
        if (position_ != input_.size()) fail("Unexpected code after the skin table");
        return result;
    }

private:
    using Type = bms::JsonValue::Type;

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
    LuaNode node(unsigned depth) {
        if (depth >= std::min(limits_.jsonDepth, 64u) || ++nodes_ > limits_.jsonNodes)
            fail("Table depth or value limit exceeded", ErrorCode::LimitExceeded);
        auto result = std::make_shared<LuaTableNode>();
        result->file = file_;
        result->position = position_ + 1;
        return result;
    }
    LuaNode value(unsigned depth) {
        const auto ch = peek();
        if (ch == L'{') return table(depth);
        auto result = node(depth);
        auto& literal = result->literal;
        if (ch == L'\'' || ch == L'"') {
            literal.type = Type::String;
            literal.string = string();
        } else if (digit(ch) || ch == L'-' || ch == L'.') {
            const auto start = position_;
            while (position_ < input_.size() &&
                   (digit(input_[position_]) || std::wstring_view(L".eE+-").find(input_[position_]) != std::wstring_view::npos))
                ++position_;
            const auto number = detail::utf8(std::wstring(input_.substr(start, position_ - start)));
            const auto end = number.data() + number.size();
            const auto parsed = std::from_chars(number.data(), end, literal.number);
            if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(literal.number))
                fail("Expected a finite decimal number");
            literal.type = Type::Number;
        } else if (letter(ch)) {
            const auto word = identifier();
            if (word == L"true" || word == L"false") {
                literal.type = Type::Boolean;
                literal.boolean = word == L"true";
            } else if (word != L"nil") {
                if (word == L"require") {
                    expect(L'(');
                    const auto name = string();
                    expect(L')');
                    result->base = require_(name);
                } else if (word == L"skin_config") {
                    result->config = true;
                } else if (const auto found = locals_.find(word); found != locals_.end()) {
                    result->base = found->second;
                } else {
                    fail("Unknown name in declarative Lua value");
                }
                if (result->base) extend(*result, *result->base);
                readAccess(*result);
            }
        } else {
            fail("Expected a literal value");
        }
        return result;
    }
    void readAccess(LuaTableNode& result) {
        for (;;) {
            if (take(L'.')) {
                result.access.emplace_back(std::wstring(identifier()));
            } else if (take(L'[')) {
                if (peek() == L'"' || peek() == L'\'') {
                    result.access.emplace_back(string());
                } else {
                    std::size_t index{};
                    if (!digit(peek())) fail("Expected a string key or array index");
                    while (position_ < input_.size() && digit(input_[position_])) {
                        if (index > limits_.jsonNodes) fail("Array index exceeds limit");
                        index = 10 * index + input_[position_++] - L'0';
                    }
                    if (!index || index > limits_.jsonNodes) fail("Expected a positive array index");
                    result.access.emplace_back(index);
                }
                expect(L']');
            } else {
                break;
            }
            if (++nodes_ > limits_.jsonNodes) fail("Value limit exceeded", ErrorCode::LimitExceeded);
        }
        if (peek() == L'(') fail("Only require with a literal module name may be called");
    }
    void extend(LuaTableNode& parent, const LuaTableNode& child) const {
        parent.height = std::max(parent.height, child.height + 1);
        if (parent.height > std::min(limits_.jsonDepth, 64u))
            fail("Table or reference depth exceeded", ErrorCode::LimitExceeded);
    }
    LuaNode table(unsigned depth) {
        auto result = node(depth);
        expect(L'{');
        result->literal.type = Type::Array;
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
            extend(*result, *item);
            if (key) {
                if (*key == L"__soluthm_lua_origin") fail("Reserved table key");
                if (!result->items.empty()) fail("Mixed table keys are not supported");
                result->literal.type = Type::Object;
                if (!result->fields.emplace(std::move(*key), std::move(item)).second)
                    fail("Duplicate table key");
            } else {
                if (result->literal.type == Type::Object) fail("Mixed table keys are not supported");
                result->items.push_back(std::move(item));
            }
            if (take(L'}')) break;
            if (!take(L',') && !take(L';')) fail("Expected a table field separator");
        }
        return result;
    }

    std::wstring_view input_;
    const Limits& limits_;
    const std::string& path_;
    std::shared_ptr<const std::filesystem::path> file_;
    std::size_t& nodes_;
    Require require_;
    std::map<std::wstring_view, LuaNode> locals_;
    std::size_t position_{};
};
}
