#pragma once
#include <glaze/glaze.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace kysppc
{

using JsonValue = glz::generic;
using JsonArray = JsonValue::array_t;

inline JsonValue obj(std::initializer_list<std::pair<const std::string, JsonValue>> values)
{
    return JsonValue::object_t(values);
}

inline JsonValue arr(std::initializer_list<JsonValue> values)
{
    return JsonArray(values);
}

struct JsonOptions : glz::opts
{
    bool escape_control_characters = true;
};

template <class Value> std::string dump(const Value &value)
{
    return glz::write<JsonOptions{}>(value).value();
}

inline int integer(const JsonValue &args, const std::string &key, int fallback = -1)
{
    if (!args.contains(key))
    {
        return fallback;
    }
    if (!args[key].is_number())
    {
        throw std::runtime_error(key + " must be an integer");
    }
    double n = args[key].as<double>();
    if (!std::isfinite(n) || n != std::floor(n) || n < -2147483647.0 || n > 2147483647.0)
    {
        throw std::runtime_error(key + " must be an integer in int32 range");
    }
    return static_cast<int>(n);
}

inline bool jsonBoolean(const JsonValue& args, const std::string& key, bool fallback = false)
{
    if (!args.contains(key)) return fallback;
    if (!args[key].is_boolean()) throw std::runtime_error(key + " must be a boolean");
    return args[key].as<bool>();
}

inline std::string string(const JsonValue &args, const std::string &key, std::string fallback = {})
{
    if (!args.contains(key))
    {
        return fallback;
    }
    if (!args[key].is_string())
    {
        throw std::runtime_error(key + " must be a string");
    }
    return args[key].as<std::string>();
}

inline void require(bool condition, const std::string &reason)
{
    if (!condition)
    {
        throw std::runtime_error(reason);
    }
}

// Glaze reflects typed snapshots/results; generic JSON is confined to the MCP wire.
template <class Value> JsonValue toJson(const Value &value)
{
    JsonValue json;
    auto error = glz::read_json(json, dump(value));
    if (error) throw std::runtime_error("Cannot serialize MCP response");
    return json;
}

} // namespace kysppc
