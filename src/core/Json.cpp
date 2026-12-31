#include "Json.h"

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace nw::json {

namespace {

const std::string kEmptyString;
const std::vector<Value> kEmptyArray;
const std::vector<std::pair<std::string, Value>> kEmptyObject;

void AppendUtf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

class Parser {
public:
    explicit Parser(std::string_view text) : s_(text) {}

    bool ParseDocument(Value& out, std::string* error) {
        SkipWs();
        if (!ParseValue(out, 0)) {
            if (error) *error = error_ + " at offset " + std::to_string(pos_);
            return false;
        }
        SkipWs();
        if (pos_ != s_.size()) {
            if (error) *error = "trailing characters at offset " + std::to_string(pos_);
            return false;
        }
        return true;
    }

private:
    void SkipWs() {
        while (pos_ < s_.size()) {
            const char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool Fail(const char* message) {
        if (error_.empty()) error_ = message;
        return false;
    }

    bool ParseValue(Value& out, int depth) {
        if (depth > 64) return Fail("nesting too deep");
        if (pos_ >= s_.size()) return Fail("unexpected end of input");
        const char c = s_[pos_];
        switch (c) {
            case '{': return ParseObject(out, depth + 1);
            case '[': return ParseArray(out, depth + 1);
            case '"': {
                std::string str;
                if (!ParseString(str)) return false;
                out = Value::MakeString(std::move(str));
                return true;
            }
            case 't':
                if (s_.compare(pos_, 4, "true") == 0) { pos_ += 4; out = Value::MakeBool(true); return true; }
                return Fail("invalid literal");
            case 'f':
                if (s_.compare(pos_, 5, "false") == 0) { pos_ += 5; out = Value::MakeBool(false); return true; }
                return Fail("invalid literal");
            case 'n':
                if (s_.compare(pos_, 4, "null") == 0) { pos_ += 4; out = Value(); return true; }
                return Fail("invalid literal");
            default:
                if (c == '-' || (c >= '0' && c <= '9')) return ParseNumber(out);
                return Fail("unexpected character");
        }
    }

    bool ParseNumber(Value& out) {
        const size_t start = pos_;
        if (s_[pos_] == '-') ++pos_;
        while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        bool isFloat = false;
        if (pos_ < s_.size() && s_[pos_] == '.') {
            isFloat = true;
            ++pos_;
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            isFloat = true;
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }
        const std::string token(s_.substr(start, pos_ - start));
        if (token.empty() || token == "-") return Fail("invalid number");
        if (!isFloat) {
            char* end = nullptr;
            errno = 0;
            const long long v = std::strtoll(token.c_str(), &end, 10);
            if (errno == 0 && end && *end == '\0') {
                out = Value::MakeInt(v);
                return true;
            }
        }
        char* end = nullptr;
        const double d = std::strtod(token.c_str(), &end);
        if (!end || *end != '\0') return Fail("invalid number");
        out = Value::MakeNumber(d);
        return true;
    }

    bool ParseHex4(uint32_t& out) {
        if (pos_ + 4 > s_.size()) return Fail("truncated unicode escape");
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s_[pos_ + static_cast<size_t>(i)];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
            else return Fail("invalid unicode escape");
        }
        pos_ += 4;
        out = v;
        return true;
    }

    bool ParseString(std::string& out) {
        if (pos_ >= s_.size() || s_[pos_] != '"') return Fail("expected string");
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            const unsigned char c = static_cast<unsigned char>(s_[pos_++]);
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) return Fail("truncated escape");
                const char e = s_[pos_++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = 0;
                        if (!ParseHex4(cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF) {
                            // surrogate pair
                            if (pos_ + 1 < s_.size() && s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
                                pos_ += 2;
                                uint32_t low = 0;
                                if (!ParseHex4(low)) return false;
                                if (low >= 0xDC00 && low <= 0xDFFF) {
                                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                                } else {
                                    AppendUtf8(out, cp);
                                    cp = low;
                                }
                            }
                        }
                        AppendUtf8(out, cp);
                        break;
                    }
                    default: return Fail("invalid escape");
                }
            } else if (c < 0x20) {
                return Fail("control character in string");
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
        return Fail("unterminated string");
    }

    bool ParseArray(Value& out, int depth) {
        ++pos_;  // '['
        out = Value::MakeArray();
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == ']') { ++pos_; return true; }
        while (true) {
            Value item;
            if (!ParseValue(item, depth)) return false;
            out.push(std::move(item));
            SkipWs();
            if (pos_ >= s_.size()) return Fail("unterminated array");
            if (s_[pos_] == ',') { ++pos_; SkipWs(); continue; }
            if (s_[pos_] == ']') { ++pos_; return true; }
            return Fail("expected ',' or ']'");
        }
    }

    bool ParseObject(Value& out, int depth) {
        ++pos_;  // '{'
        out = Value::MakeObject();
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == '}') { ++pos_; return true; }
        while (true) {
            SkipWs();
            std::string key;
            if (!ParseString(key)) return false;
            SkipWs();
            if (pos_ >= s_.size() || s_[pos_] != ':') return Fail("expected ':'");
            ++pos_;
            SkipWs();
            Value val;
            if (!ParseValue(val, depth)) return false;
            out.set(std::move(key), std::move(val));
            SkipWs();
            if (pos_ >= s_.size()) return Fail("unterminated object");
            if (s_[pos_] == ',') { ++pos_; continue; }
            if (s_[pos_] == '}') { ++pos_; return true; }
            return Fail("expected ',' or '}'");
        }
    }

    std::string_view s_;
    size_t pos_ = 0;
    std::string error_;
};

void DumpString(std::string& out, std::string_view s) {
    out.push_back('"');
    for (const unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
}

void DumpValue(std::string& out, const Value& v, int indent, int level) {
    const bool pretty = indent >= 0;
    auto newline = [&](int depth) {
        if (!pretty) return;
        out.push_back('\n');
        out.append(static_cast<size_t>(depth) * static_cast<size_t>(indent), ' ');
    };

    switch (v.type()) {
        case Value::Type::Null: out += "null"; break;
        case Value::Type::Bool: out += v.asBool() ? "true" : "false"; break;
        case Value::Type::Number: {
            char buf[64];
            if (v.isInteger()) {
                std::snprintf(buf, sizeof(buf), "%lld", v.asInt());
            } else {
                std::snprintf(buf, sizeof(buf), "%.17g", v.asNumber());
            }
            out += buf;
            break;
        }
        case Value::Type::String: DumpString(out, v.asString()); break;
        case Value::Type::Array: {
            const auto& items = v.items();
            if (items.empty()) { out += "[]"; break; }
            out.push_back('[');
            for (size_t i = 0; i < items.size(); ++i) {
                if (i) out.push_back(',');
                newline(level + 1);
                DumpValue(out, items[i], indent, level + 1);
            }
            newline(level);
            out.push_back(']');
            break;
        }
        case Value::Type::Object: {
            const auto& members = v.members();
            if (members.empty()) { out += "{}"; break; }
            out.push_back('{');
            for (size_t i = 0; i < members.size(); ++i) {
                if (i) out.push_back(',');
                newline(level + 1);
                DumpString(out, members[i].first);
                out += pretty ? ": " : ":";
                DumpValue(out, members[i].second, indent, level + 1);
            }
            newline(level);
            out.push_back('}');
            break;
        }
    }
}

}  // namespace

Value Value::MakeBool(bool v) {
    Value x;
    x.type_ = Type::Bool;
    x.bool_ = v;
    return x;
}

Value Value::MakeInt(long long v) {
    Value x;
    x.type_ = Type::Number;
    x.isInt_ = true;
    x.int_ = v;
    x.num_ = static_cast<double>(v);
    return x;
}

Value Value::MakeNumber(double v) {
    Value x;
    x.type_ = Type::Number;
    x.num_ = v;
    return x;
}

Value Value::MakeString(std::string v) {
    Value x;
    x.type_ = Type::String;
    x.str_ = std::move(v);
    return x;
}

Value Value::MakeArray() {
    Value x;
    x.type_ = Type::Array;
    return x;
}

Value Value::MakeObject() {
    Value x;
    x.type_ = Type::Object;
    return x;
}

long long Value::asInt(long long def) const {
    if (type_ != Type::Number) return def;
    return isInt_ ? int_ : static_cast<long long>(num_);
}

const std::string& Value::asString() const {
    return type_ == Type::String ? str_ : kEmptyString;
}

const std::vector<Value>& Value::items() const {
    return type_ == Type::Array ? arr_ : kEmptyArray;
}

void Value::push(Value v) {
    if (type_ != Type::Array) {
        type_ = Type::Array;
        arr_.clear();
    }
    arr_.push_back(std::move(v));
}

const std::vector<std::pair<std::string, Value>>& Value::members() const {
    return type_ == Type::Object ? obj_ : kEmptyObject;
}

const Value* Value::find(std::string_view key) const {
    if (type_ != Type::Object) return nullptr;
    for (const auto& kv : obj_) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

Value* Value::find(std::string_view key) {
    if (type_ != Type::Object) return nullptr;
    for (auto& kv : obj_) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

Value& Value::set(std::string key, Value v) {
    if (type_ != Type::Object) {
        type_ = Type::Object;
        obj_.clear();
    }
    for (auto& kv : obj_) {
        if (kv.first == key) {
            kv.second = std::move(v);
            return kv.second;
        }
    }
    obj_.emplace_back(std::move(key), std::move(v));
    return obj_.back().second;
}

bool Parse(std::string_view text, Value& out, std::string* error) {
    Parser p(text);
    return p.ParseDocument(out, error);
}

std::string Dump(const Value& value, int indent) {
    std::string out;
    DumpValue(out, value, indent, 0);
    return out;
}

}  // namespace nw::json
