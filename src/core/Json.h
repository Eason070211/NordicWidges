#pragma once
// Json.h - minimal, dependency-free JSON value / parser / serializer.
// Only what NordicWidgets needs: objects, arrays, strings, numbers, booleans, null.

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nw::json {

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Value() = default;

    static Value MakeBool(bool v);
    static Value MakeInt(long long v);
    static Value MakeNumber(double v);
    static Value MakeString(std::string v);
    static Value MakeArray();
    static Value MakeObject();

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    bool asBool(bool def = false) const { return type_ == Type::Bool ? bool_ : def; }
    long long asInt(long long def = 0) const;
    double asNumber(double def = 0.0) const { return type_ == Type::Number ? num_ : def; }
    bool isInteger() const { return type_ == Type::Number && isInt_; }
    const std::string& asString() const;

    // Array helpers
    const std::vector<Value>& items() const;
    void push(Value v);

    // Object helpers
    const std::vector<std::pair<std::string, Value>>& members() const;
    const Value* find(std::string_view key) const;
    Value* find(std::string_view key);
    Value& set(std::string key, Value v);  // replaces an existing key in place, else appends

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    bool isInt_ = false;
    long long int_ = 0;
    double num_ = 0.0;
    std::string str_;
    std::vector<Value> arr_;
    std::vector<std::pair<std::string, Value>> obj_;
};

// Parses a complete JSON document. Returns false and sets *error (if provided) on failure.
bool Parse(std::string_view text, Value& out, std::string* error = nullptr);

// Serializes a value. indent < 0 produces compact output; indent >= 0 pretty-prints.
std::string Dump(const Value& value, int indent = 2);

}  // namespace nw::json
