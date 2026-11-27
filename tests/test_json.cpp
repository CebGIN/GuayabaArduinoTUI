#include "tests.hpp"

#include "Json.hpp"

void run_json_tests() {
    using gatu::JsonValue;

    const std::string sample = R"json({
        "detected_ports": [
            {
                "port": {
                    "address": "/dev/ttyUSB0",
                    "protocol": "serial",
                    "protocol_label": "Serial Port (USB)",
                    "properties": {"vid": "0x0403", "pid": "0x6001", "serialNumber": "A5069RR4"}
                }
            }
        ]
    })json";

    JsonValue document;
    std::string error;
    CHECK(JsonValue::parse(sample, document, &error));

    const JsonValue* ports = document.find("detected_ports");
    CHECK(ports != nullptr && ports->is_array());
    CHECK(ports->items().size() == 1);

    const JsonValue* port = ports->items().front().find("port");
    CHECK(port != nullptr);
    CHECK(port->string_or("address") == "/dev/ttyUSB0");
    CHECK(port->string_or("protocol") == "serial");

    const JsonValue* properties = port->find("properties");
    CHECK(properties != nullptr);
    CHECK(properties->string_or("vid") == "0x0403");
    CHECK(properties->string_or("serialNumber") == "A5069RR4");

    // Escapes, including a UTF-8 surrogate pair.
    JsonValue escaped;
    CHECK(JsonValue::parse(R"({"text":"a\nb\t\"c\" \u00e9 \ud83d\ude00","n":-12.5e2,"b":true})",
                           escaped, &error));
    CHECK(escaped.string_or("text") == "a\nb\t\"c\" \xC3\xA9 \xF0\x9F\x98\x80");
    CHECK(escaped.number_or("n") == -1250.0);
    CHECK(escaped.bool_or("b"));

    // Missing keys are safe.
    CHECK(escaped.string_or("nope", "fallback") == "fallback");
    CHECK(escaped.number_or("nope", 7) == 7);

    // Malformed input reports an error and leaves the value null.
    JsonValue broken;
    error.clear();
    CHECK(!JsonValue::parse("{\"a\": }", broken, &error));
    CHECK(!error.empty());
    CHECK(broken.is_null());

    JsonValue trailing;
    CHECK(!JsonValue::parse("{} extra", trailing, &error));
}
