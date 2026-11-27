#ifndef GUAYABA_ARDUINO_TUI_JSON_HPP
#define GUAYABA_ARDUINO_TUI_JSON_HPP

#include <map>
#include <string>
#include <vector>

namespace gatu {

/*
    Minimal JSON reader for the output of `arduino-cli ... --format json`.

    It exists so the app keeps the engine's rule of zero external dependencies.
    It is a reader only: no writer, no comments, no trailing commas. Numbers are
    doubles because every number arduino-cli reports fits in one.
*/
class JsonValue {
public:
    enum class Type {
        Null,
        Bool,
        Number,
        String,
        Array,
        Object,
    };

    JsonValue() = default;

    static bool parse(const std::string& text, JsonValue& out, std::string* error = nullptr);

    Type type() const { return value_type; }
    bool is_null() const { return value_type == Type::Null; }
    bool is_bool() const { return value_type == Type::Bool; }
    bool is_number() const { return value_type == Type::Number; }
    bool is_string() const { return value_type == Type::String; }
    bool is_array() const { return value_type == Type::Array; }
    bool is_object() const { return value_type == Type::Object; }

    bool as_bool() const { return bool_value; }
    double as_number() const { return number_value; }
    const std::string& as_string() const { return string_value; }

    const std::vector<JsonValue>& items() const { return array_items; }

    // Empty when this value is not an object or the key is absent.
    const JsonValue* find(const std::string& key) const;

    // Convenience accessors that never throw: they return the fallback when the
    // value is missing or of another type.
    std::string string_or(const std::string& key, const std::string& fallback = {}) const;
    double number_or(const std::string& key, double fallback = 0.0) const;
    bool bool_or(const std::string& key, bool fallback = false) const;

private:
    friend class JsonParser;

    Type value_type = Type::Null;
    bool bool_value = false;
    double number_value = 0.0;
    std::string string_value;
    std::vector<JsonValue> array_items;
    std::map<std::string, JsonValue> object_items;
};

} // namespace gatu

#endif // GUAYABA_ARDUINO_TUI_JSON_HPP
