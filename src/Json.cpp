#include "Json.hpp"

#include <cctype>
#include <cmath>
#include <cstdlib>

namespace gatu {

namespace {

void append_utf8(std::string& out, unsigned int codepoint) {
    if (codepoint <= 0x7F) {
        out.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
}

int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

} // namespace

class JsonParser {
public:
    JsonParser(const std::string& text, std::string* error)
        : text(text), error(error) {}

    bool run(JsonValue& out) {
        skip_whitespace();
        if (!parse_value(out)) return false;
        skip_whitespace();
        if (position != text.size()) {
            return fail("texto extra despues del valor JSON");
        }
        return true;
    }

private:
    const std::string& text;
    std::string* error;
    std::size_t position = 0;

    bool fail(const std::string& message) {
        if (error != nullptr) {
            *error = message + " (posicion " + std::to_string(position) + ")";
        }
        return false;
    }

    void skip_whitespace() {
        while (position < text.size()) {
            const char c = text[position];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++position;
            } else {
                break;
            }
        }
    }

    bool consume(char expected) {
        if (position >= text.size() || text[position] != expected) return false;
        ++position;
        return true;
    }

    bool parse_value(JsonValue& out) {
        if (position >= text.size()) return fail("se esperaba un valor");

        switch (text[position]) {
            case '{': return parse_object(out);
            case '[': return parse_array(out);
            case '"': {
                out.value_type = JsonValue::Type::String;
                return parse_string(out.string_value);
            }
            case 't':
            case 'f':
            case 'n':
                return parse_keyword(out);
            default:
                return parse_number(out);
        }
    }

    bool parse_keyword(JsonValue& out) {
        if (text.compare(position, 4, "true") == 0) {
            position += 4;
            out.value_type = JsonValue::Type::Bool;
            out.bool_value = true;
            return true;
        }
        if (text.compare(position, 5, "false") == 0) {
            position += 5;
            out.value_type = JsonValue::Type::Bool;
            out.bool_value = false;
            return true;
        }
        if (text.compare(position, 4, "null") == 0) {
            position += 4;
            out.value_type = JsonValue::Type::Null;
            return true;
        }
        return fail("palabra clave desconocida");
    }

    bool parse_number(JsonValue& out) {
        const std::size_t start = position;

        if (position < text.size() && (text[position] == '-' || text[position] == '+')) {
            ++position;
        }
        bool digits = false;
        while (position < text.size() && std::isdigit(static_cast<unsigned char>(text[position]))) {
            digits = true;
            ++position;
        }
        if (position < text.size() && text[position] == '.') {
            ++position;
            while (position < text.size()
                   && std::isdigit(static_cast<unsigned char>(text[position]))) {
                digits = true;
                ++position;
            }
        }
        if (position < text.size() && (text[position] == 'e' || text[position] == 'E')) {
            ++position;
            if (position < text.size() && (text[position] == '-' || text[position] == '+')) {
                ++position;
            }
            while (position < text.size()
                   && std::isdigit(static_cast<unsigned char>(text[position]))) {
                ++position;
            }
        }

        if (!digits) return fail("numero no valido");

        out.value_type = JsonValue::Type::Number;
        out.number_value = std::strtod(text.substr(start, position - start).c_str(), nullptr);
        return true;
    }

    bool parse_string(std::string& out) {
        if (!consume('"')) return fail("se esperaba una cadena");

        out.clear();
        while (position < text.size()) {
            const char c = text[position++];
            if (c == '"') return true;

            if (c != '\\') {
                out.push_back(c);
                continue;
            }

            if (position >= text.size()) return fail("escape incompleto");

            const char escape = text[position++];
            switch (escape) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    if (position + 4 > text.size()) return fail("escape \\u incompleto");
                    unsigned int codepoint = 0;
                    for (int i = 0; i < 4; ++i) {
                        const int digit = hex_digit(text[position + i]);
                        if (digit < 0) return fail("escape \\u no hexadecimal");
                        codepoint = (codepoint << 4) | static_cast<unsigned int>(digit);
                    }
                    position += 4;

                    // Surrogate pair: combine the low half when it follows.
                    if (codepoint >= 0xD800 && codepoint <= 0xDBFF
                        && position + 6 <= text.size()
                        && text[position] == '\\' && text[position + 1] == 'u') {
                        unsigned int low = 0;
                        bool valid = true;
                        for (int i = 0; i < 4; ++i) {
                            const int digit = hex_digit(text[position + 2 + i]);
                            if (digit < 0) {
                                valid = false;
                                break;
                            }
                            low = (low << 4) | static_cast<unsigned int>(digit);
                        }
                        if (valid && low >= 0xDC00 && low <= 0xDFFF) {
                            codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low - 0xDC00);
                            position += 6;
                        }
                    }

                    append_utf8(out, codepoint);
                    break;
                }
                default:
                    return fail("escape desconocido");
            }
        }

        return fail("cadena sin cerrar");
    }

    bool parse_array(JsonValue& out) {
        if (!consume('[')) return false;
        out.value_type = JsonValue::Type::Array;
        out.array_items.clear();

        skip_whitespace();
        if (consume(']')) return true;

        while (true) {
            JsonValue item;
            skip_whitespace();
            if (!parse_value(item)) return false;
            out.array_items.push_back(std::move(item));

            skip_whitespace();
            if (consume(']')) return true;
            if (!consume(',')) return fail("se esperaba ',' o ']'");
        }
    }

    bool parse_object(JsonValue& out) {
        if (!consume('{')) return false;
        out.value_type = JsonValue::Type::Object;
        out.object_items.clear();

        skip_whitespace();
        if (consume('}')) return true;

        while (true) {
            std::string key;
            skip_whitespace();
            if (!parse_string(key)) return false;

            skip_whitespace();
            if (!consume(':')) return fail("se esperaba ':'");

            JsonValue value;
            skip_whitespace();
            if (!parse_value(value)) return false;
            out.object_items[std::move(key)] = std::move(value);

            skip_whitespace();
            if (consume('}')) return true;
            if (!consume(',')) return fail("se esperaba ',' o '}'");
        }
    }
};

bool JsonValue::parse(const std::string& text, JsonValue& out, std::string* error) {
    out = JsonValue();

    // Parse into a local so a failure leaves the caller's value untouched.
    JsonValue parsed;
    JsonParser parser(text, error);
    if (!parser.run(parsed)) return false;

    out = std::move(parsed);
    return true;
}

const JsonValue* JsonValue::find(const std::string& key) const {
    if (value_type != Type::Object) return nullptr;
    const auto it = object_items.find(key);
    return it == object_items.end() ? nullptr : &it->second;
}

std::string JsonValue::string_or(const std::string& key, const std::string& fallback) const {
    const JsonValue* value = find(key);
    if (value == nullptr || !value->is_string()) return fallback;
    return value->as_string();
}

double JsonValue::number_or(const std::string& key, double fallback) const {
    const JsonValue* value = find(key);
    if (value == nullptr || !value->is_number()) return fallback;
    return value->as_number();
}

bool JsonValue::bool_or(const std::string& key, bool fallback) const {
    const JsonValue* value = find(key);
    if (value == nullptr || !value->is_bool()) return fallback;
    return value->as_bool();
}

} // namespace gatu
