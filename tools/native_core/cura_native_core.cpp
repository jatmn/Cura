#define PY_SSIZE_T_CLEAN
#include <Python.h>

#define NPY_NO_DEPRECATED_API NPY_1_20_API_VERSION
#include <numpy/arrayobject.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
struct PresetEntry
{
    Py_ssize_t index = 0;
    long weight = 0;
    std::string preset_id;
    PyObject* object = nullptr;
};

struct PluginEntry
{
    std::string id;
    int use = 0;
    PyObject* slots = nullptr;
    PyObject* address = nullptr;
    long port = 0;
    PyObject* plugin_name = nullptr;
    PyObject* plugin_version = nullptr;
};

struct ObjectModelEntry
{
    PyObject* node = nullptr;
    std::string name;
    bool is_group = false;
    bool is_sliceable = false;
    bool parent_is_group = false;
    bool filter_current_plate = false;
    PyObject* build_plate_object = Py_None;
    long build_plate = 0;
    long active_build_plate = 0;
    bool selected = false;
    bool outside_build_area = false;
    PyObject* stack = nullptr;
    bool anti_overhang = false;
    bool support_mesh = false;
    bool cutting_mesh = false;
    bool infill_mesh = false;
    PyObject* extruder_position = Py_None;
    long print_order = 0;
    long discovery_index = 0;
    long model_order = 0;
};

struct ObjectNameInfo
{
    std::map<long, ObjectModelEntry*> indexed;
    std::vector<ObjectModelEntry*> rename;
    bool is_group = false;
};

PyObject* get_item(PyObject* object, const char* key)
{
    return PyDict_Check(object) ? PyDict_GetItemString(object, key) : nullptr;
}

std::string as_string(PyObject* object)
{
    if (object == nullptr)
    {
        return {};
    }
    PyObject* str = PyObject_Str(object);
    if (str == nullptr)
    {
        PyErr_Clear();
        return {};
    }
    const char* data = PyUnicode_AsUTF8(str);
    std::string result = data != nullptr ? data : "";
    Py_DECREF(str);
    return result;
}

long as_long(PyObject* object, long fallback = 0)
{
    if (object == nullptr)
    {
        return fallback;
    }
    const long result = PyLong_AsLong(object);
    if (PyErr_Occurred())
    {
        PyErr_Clear();
        return fallback;
    }
    return result;
}

int object_equals_long(PyObject* object, long value)
{
    PyObject* expected = PyLong_FromLong(value);
    if (expected == nullptr)
    {
        return -1;
    }
    const int result = PyObject_RichCompareBool(object, expected, Py_EQ);
    Py_DECREF(expected);
    return result;
}

int as_bool(PyObject* object, int fallback = 0)
{
    if (object == nullptr)
    {
        return fallback;
    }
    const int result = PyObject_IsTrue(object);
    if (result < 0)
    {
        return -1;
    }
    return result;
}

bool starts_with(const std::string& value, const std::string& prefix)
{
    return value.rfind(prefix, 0) == 0;
}

bool is_plugin_translation_name(const std::string& value)
{
    return starts_with(value, "marketplace.") || starts_with(value, "third_party.");
}

bool is_plugin_translation_kind(const std::string& value)
{
    return starts_with(value, "marketplace_") || starts_with(value, "third_party_");
}

std::string object_to_string(PyObject* object)
{
    PyObject* text = PyObject_Str(object);
    if (text == nullptr)
    {
        throw std::runtime_error("could not convert object to string");
    }
    const char* data = PyUnicode_AsUTF8(text);
    if (data == nullptr)
    {
        Py_DECREF(text);
        throw std::runtime_error("could not encode object string");
    }
    std::string result(data);
    Py_DECREF(text);
    return result;
}

void fnv_update(std::uint64_t& hash, const std::string& value)
{
    for (const unsigned char character : value)
    {
        hash ^= character;
        hash *= 1099511628211ULL;
    }
    hash ^= 0;
    hash *= 1099511628211ULL;
}

std::string parsed_cache_key_string(const std::string& source_path, const std::string& resource_type,
                                    PyObject* setting_version, PyObject* profile_id)
{
    std::uint64_t hash = 14695981039346656037ULL;
    fnv_update(hash, source_path);
    fnv_update(hash, resource_type);
    fnv_update(hash, object_to_string(setting_version));
    fnv_update(hash, object_to_string(profile_id));
    std::ostringstream stream;
    stream << std::hex << std::setw(16) << std::setfill('0') << hash;
    return stream.str();
}

PyObject* none_for_optional(PyObject* object)
{
    return object == nullptr ? Py_None : object;
}

PyObject* parsed_cache_key(PyObject*, PyObject* args)
{
    const char* source_path = nullptr;
    const char* resource_type = nullptr;
    PyObject* setting_version = Py_None;
    PyObject* profile_id = Py_None;
    if (!PyArg_ParseTuple(args, "ss|OO:parsed_cache_key", &source_path, &resource_type, &setting_version, &profile_id))
    {
        return nullptr;
    }

    try
    {
        return PyUnicode_FromString(parsed_cache_key_string(source_path, resource_type, setting_version, profile_id).c_str());
    }
    catch (const std::exception& error)
    {
        PyErr_SetString(PyExc_RuntimeError, error.what());
        return nullptr;
    }
}

PyObject* parsed_cache_validate_payload(PyObject*, PyObject* args)
{
    PyObject* payload = nullptr;
    const char* source_path = nullptr;
    long long source_mtime_ns = 0;
    long schema_version = 0;
    const char* resource_type = nullptr;
    PyObject* setting_version = Py_None;
    PyObject* profile_id = Py_None;
    if (!PyArg_ParseTuple(args, "OsLls|OO:parsed_cache_validate_payload", &payload, &source_path, &source_mtime_ns,
                          &schema_version, &resource_type, &setting_version, &profile_id))
    {
        return nullptr;
    }
    if (!PyDict_Check(payload))
    {
        Py_RETURN_NONE;
    }
    PyObject* metadata = PyDict_GetItemString(payload, "metadata");
    PyObject* data = PyDict_GetItemString(payload, "data");
    if (!PyDict_Check(metadata) || !PyDict_Check(data))
    {
        Py_RETURN_NONE;
    }

    PyObject* expected_schema = PyLong_FromLong(schema_version);
    PyObject* expected_path = PyUnicode_FromString(source_path);
    PyObject* expected_mtime = PyLong_FromLongLong(source_mtime_ns);
    PyObject* expected_type = PyUnicode_FromString(resource_type);
    PyObject* actual_schema = PyDict_GetItemString(metadata, "schema_version");
    PyObject* actual_path = PyDict_GetItemString(metadata, "source_path");
    PyObject* actual_mtime = PyDict_GetItemString(metadata, "source_mtime_ns");
    PyObject* actual_type = PyDict_GetItemString(metadata, "resource_type");
    const bool has_required_metadata = actual_schema != nullptr && actual_path != nullptr && actual_mtime != nullptr && actual_type != nullptr;
    const bool valid = has_required_metadata &&
        PyObject_RichCompareBool(actual_schema, expected_schema, Py_EQ) == 1 &&
        PyObject_RichCompareBool(actual_path, expected_path, Py_EQ) == 1 &&
        PyObject_RichCompareBool(actual_mtime, expected_mtime, Py_EQ) == 1 &&
        PyObject_RichCompareBool(actual_type, expected_type, Py_EQ) == 1 &&
        PyObject_RichCompareBool(none_for_optional(PyDict_GetItemString(metadata, "setting_version")), setting_version, Py_EQ) == 1 &&
        PyObject_RichCompareBool(none_for_optional(PyDict_GetItemString(metadata, "profile_id")), profile_id, Py_EQ) == 1;
    Py_DECREF(expected_schema);
    Py_DECREF(expected_path);
    Py_DECREF(expected_mtime);
    Py_DECREF(expected_type);
    if (!valid)
    {
        if (PyErr_Occurred())
        {
            PyErr_Clear();
        }
        Py_RETURN_NONE;
    }
    Py_INCREF(data);
    return data;
}

PyObject* parsed_cache_build_payload(PyObject*, PyObject* args)
{
    PyObject* data = nullptr;
    const char* source_path = nullptr;
    long long source_mtime_ns = 0;
    long schema_version = 0;
    const char* resource_type = nullptr;
    PyObject* setting_version = Py_None;
    PyObject* profile_id = Py_None;
    if (!PyArg_ParseTuple(args, "OsLls|OO:parsed_cache_build_payload", &data, &source_path, &source_mtime_ns,
                          &schema_version, &resource_type, &setting_version, &profile_id))
    {
        return nullptr;
    }
    PyObject* metadata = Py_BuildValue("{s:l,s:s,s:L,s:s,s:O,s:O}",
                                       "schema_version", schema_version,
                                       "source_path", source_path,
                                       "source_mtime_ns", source_mtime_ns,
                                       "resource_type", resource_type,
                                       "setting_version", setting_version,
                                       "profile_id", profile_id);
    if (metadata == nullptr)
    {
        return nullptr;
    }
    PyObject* payload = Py_BuildValue("{s:O,s:O}", "metadata", metadata, "data", data);
    Py_DECREF(metadata);
    return payload;
}

void append_utf8(std::string& output, unsigned int codepoint)
{
    if (codepoint <= 0x7F)
    {
        output.push_back(static_cast<char>(codepoint));
    }
    else if (codepoint <= 0x7FF)
    {
        output.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    else if (codepoint <= 0xFFFF)
    {
        output.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    else
    {
        output.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
}

bool append_json_string(std::string& output, const char* value, Py_ssize_t length)
{
    output.push_back('"');
    for (Py_ssize_t index = 0; index < length; ++index)
    {
        const unsigned char character = static_cast<unsigned char>(value[index]);
        switch (character)
        {
        case '"':
            output += "\\\"";
            break;
        case '\\':
            output += "\\\\";
            break;
        case '\b':
            output += "\\b";
            break;
        case '\f':
            output += "\\f";
            break;
        case '\n':
            output += "\\n";
            break;
        case '\r':
            output += "\\r";
            break;
        case '\t':
            output += "\\t";
            break;
        default:
            if (character < 0x20)
            {
                static const char* digits = "0123456789abcdef";
                output += "\\u00";
                output.push_back(digits[character >> 4]);
                output.push_back(digits[character & 0x0F]);
            }
            else
            {
                output.push_back(static_cast<char>(character));
            }
        }
    }
    output.push_back('"');
    return true;
}

bool append_json_value(std::string& output, PyObject* value);

bool append_json_sequence(std::string& output, PyObject* value)
{
    PyObject* sequence = PySequence_Fast(value, "cache JSON arrays must be sequences");
    if (sequence == nullptr)
    {
        return false;
    }
    output.push_back('[');
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        if (index > 0)
        {
            output.push_back(',');
        }
        if (!append_json_value(output, PySequence_Fast_GET_ITEM(sequence, index)))
        {
            Py_DECREF(sequence);
            return false;
        }
    }
    Py_DECREF(sequence);
    output.push_back(']');
    return true;
}

bool append_json_dict(std::string& output, PyObject* value)
{
    output.push_back('{');
    PyObject* key = nullptr;
    PyObject* item = nullptr;
    Py_ssize_t position = 0;
    bool first = true;
    while (PyDict_Next(value, &position, &key, &item))
    {
        if (!PyUnicode_Check(key))
        {
            PyErr_SetString(PyExc_TypeError, "cache JSON object keys must be strings");
            return false;
        }
        Py_ssize_t key_length = 0;
        const char* key_text = PyUnicode_AsUTF8AndSize(key, &key_length);
        if (key_text == nullptr)
        {
            return false;
        }
        if (!first)
        {
            output.push_back(',');
        }
        first = false;
        append_json_string(output, key_text, key_length);
        output.push_back(':');
        if (!append_json_value(output, item))
        {
            return false;
        }
    }
    output.push_back('}');
    return true;
}

bool append_json_value(std::string& output, PyObject* value)
{
    if (value == Py_None)
    {
        output += "null";
        return true;
    }
    if (PyBool_Check(value))
    {
        output += value == Py_True ? "true" : "false";
        return true;
    }
    if (PyLong_Check(value))
    {
        PyObject* text = PyObject_Str(value);
        if (text == nullptr)
        {
            return false;
        }
        const char* data = PyUnicode_AsUTF8(text);
        if (data == nullptr)
        {
            Py_DECREF(text);
            return false;
        }
        output += data;
        Py_DECREF(text);
        return true;
    }
    if (PyFloat_Check(value))
    {
        const double number = PyFloat_AS_DOUBLE(value);
        if (!std::isfinite(number))
        {
            PyErr_SetString(PyExc_ValueError, "cache JSON floats must be finite");
            return false;
        }
        std::ostringstream stream;
        stream << std::setprecision(17) << number;
        std::string text = stream.str();
        if (text.find_first_of(".eE") == std::string::npos)
        {
            text += ".0";
        }
        output += text;
        return true;
    }
    if (PyUnicode_Check(value))
    {
        Py_ssize_t length = 0;
        const char* data = PyUnicode_AsUTF8AndSize(value, &length);
        return data != nullptr && append_json_string(output, data, length);
    }
    if (PyDict_Check(value))
    {
        return append_json_dict(output, value);
    }
    if (PyList_Check(value) || PyTuple_Check(value))
    {
        return append_json_sequence(output, value);
    }
    PyErr_SetString(PyExc_TypeError, "cache payload contains a value that cannot be serialized as native JSON");
    return false;
}

class JsonParser
{
public:
    explicit JsonParser(const std::string& input) : text(input) {}

    PyObject* parse()
    {
        skip_whitespace();
        PyObject* result = parse_value();
        if (result == nullptr)
        {
            return nullptr;
        }
        skip_whitespace();
        if (position != text.size())
        {
            Py_DECREF(result);
            PyErr_SetString(PyExc_ValueError, "trailing data in cache JSON");
            return nullptr;
        }
        return result;
    }

private:
    const std::string& text;
    std::size_t position = 0;

    void skip_whitespace()
    {
        while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position])))
        {
            ++position;
        }
    }

    bool consume(char expected)
    {
        skip_whitespace();
        if (position < text.size() && text[position] == expected)
        {
            ++position;
            return true;
        }
        return false;
    }

    bool consume_literal(const char* literal)
    {
        const std::size_t length = std::strlen(literal);
        if (text.compare(position, length, literal) == 0)
        {
            position += length;
            return true;
        }
        return false;
    }

    PyObject* parse_value()
    {
        skip_whitespace();
        if (position >= text.size())
        {
            PyErr_SetString(PyExc_ValueError, "unexpected end of cache JSON");
            return nullptr;
        }
        switch (text[position])
        {
        case '{':
            return parse_object();
        case '[':
            return parse_array();
        case '"':
            return parse_string_object();
        case 't':
            if (consume_literal("true"))
            {
                Py_RETURN_TRUE;
            }
            break;
        case 'f':
            if (consume_literal("false"))
            {
                Py_RETURN_FALSE;
            }
            break;
        case 'n':
            if (consume_literal("null"))
            {
                Py_RETURN_NONE;
            }
            break;
        default:
            if (text[position] == '-' || std::isdigit(static_cast<unsigned char>(text[position])))
            {
                return parse_number();
            }
        }
        PyErr_SetString(PyExc_ValueError, "invalid cache JSON value");
        return nullptr;
    }

    PyObject* parse_object()
    {
        if (!consume('{'))
        {
            PyErr_SetString(PyExc_ValueError, "expected cache JSON object");
            return nullptr;
        }
        PyObject* result = PyDict_New();
        if (result == nullptr)
        {
            return nullptr;
        }
        if (consume('}'))
        {
            return result;
        }
        while (true)
        {
            std::string key;
            if (!parse_string(key))
            {
                Py_DECREF(result);
                return nullptr;
            }
            if (!consume(':'))
            {
                Py_DECREF(result);
                PyErr_SetString(PyExc_ValueError, "expected ':' in cache JSON object");
                return nullptr;
            }
            PyObject* value = parse_value();
            if (value == nullptr)
            {
                Py_DECREF(result);
                return nullptr;
            }
            PyObject* key_object = PyUnicode_FromStringAndSize(key.data(), static_cast<Py_ssize_t>(key.size()));
            if (key_object == nullptr)
            {
                Py_DECREF(value);
                Py_DECREF(result);
                return nullptr;
            }
            const int set_result = PyDict_SetItem(result, key_object, value);
            Py_DECREF(key_object);
            Py_DECREF(value);
            if (set_result < 0)
            {
                Py_DECREF(result);
                return nullptr;
            }
            if (consume('}'))
            {
                return result;
            }
            if (!consume(','))
            {
                Py_DECREF(result);
                PyErr_SetString(PyExc_ValueError, "expected ',' in cache JSON object");
                return nullptr;
            }
        }
    }

    PyObject* parse_array()
    {
        if (!consume('['))
        {
            PyErr_SetString(PyExc_ValueError, "expected cache JSON array");
            return nullptr;
        }
        PyObject* result = PyList_New(0);
        if (result == nullptr)
        {
            return nullptr;
        }
        if (consume(']'))
        {
            return result;
        }
        while (true)
        {
            PyObject* value = parse_value();
            if (value == nullptr)
            {
                Py_DECREF(result);
                return nullptr;
            }
            const int append_result = PyList_Append(result, value);
            Py_DECREF(value);
            if (append_result < 0)
            {
                Py_DECREF(result);
                return nullptr;
            }
            if (consume(']'))
            {
                return result;
            }
            if (!consume(','))
            {
                Py_DECREF(result);
                PyErr_SetString(PyExc_ValueError, "expected ',' in cache JSON array");
                return nullptr;
            }
        }
    }

    PyObject* parse_string_object()
    {
        std::string value;
        if (!parse_string(value))
        {
            return nullptr;
        }
        return PyUnicode_FromStringAndSize(value.data(), static_cast<Py_ssize_t>(value.size()));
    }

    bool parse_string(std::string& result)
    {
        skip_whitespace();
        if (position >= text.size() || text[position] != '"')
        {
            PyErr_SetString(PyExc_ValueError, "expected cache JSON string");
            return false;
        }
        ++position;
        while (position < text.size())
        {
            const unsigned char character = static_cast<unsigned char>(text[position++]);
            if (character == '"')
            {
                return true;
            }
            if (character == '\\')
            {
                if (position >= text.size())
                {
                    PyErr_SetString(PyExc_ValueError, "unterminated cache JSON escape");
                    return false;
                }
                const char escape = text[position++];
                switch (escape)
                {
                case '"':
                case '\\':
                case '/':
                    result.push_back(escape);
                    break;
                case 'b':
                    result.push_back('\b');
                    break;
                case 'f':
                    result.push_back('\f');
                    break;
                case 'n':
                    result.push_back('\n');
                    break;
                case 'r':
                    result.push_back('\r');
                    break;
                case 't':
                    result.push_back('\t');
                    break;
                case 'u':
                    if (!parse_unicode_escape(result))
                    {
                        return false;
                    }
                    break;
                default:
                    PyErr_SetString(PyExc_ValueError, "invalid cache JSON escape");
                    return false;
                }
            }
            else
            {
                if (character < 0x20)
                {
                    PyErr_SetString(PyExc_ValueError, "invalid cache JSON control character");
                    return false;
                }
                result.push_back(static_cast<char>(character));
            }
        }
        PyErr_SetString(PyExc_ValueError, "unterminated cache JSON string");
        return false;
    }

    bool parse_unicode_escape(std::string& result)
    {
        unsigned int codepoint = 0;
        if (!parse_four_hex_digits(codepoint))
        {
            return false;
        }

        if (codepoint >= 0xD800 && codepoint <= 0xDBFF)
        {
            if (position + 6 > text.size() || text[position] != '\\' || text[position + 1] != 'u')
            {
                PyErr_SetString(PyExc_ValueError, "missing low surrogate in cache JSON unicode escape");
                return false;
            }
            position += 2;
            unsigned int low_surrogate = 0;
            if (!parse_four_hex_digits(low_surrogate))
            {
                return false;
            }
            if (low_surrogate < 0xDC00 || low_surrogate > 0xDFFF)
            {
                PyErr_SetString(PyExc_ValueError, "invalid low surrogate in cache JSON unicode escape");
                return false;
            }
            codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low_surrogate - 0xDC00);
        }
        else if (codepoint >= 0xDC00 && codepoint <= 0xDFFF)
        {
            PyErr_SetString(PyExc_ValueError, "unexpected low surrogate in cache JSON unicode escape");
            return false;
        }

        append_utf8(result, codepoint);
        return true;
    }

    bool parse_four_hex_digits(unsigned int& codepoint)
    {
        if (position + 4 > text.size())
        {
            PyErr_SetString(PyExc_ValueError, "invalid cache JSON unicode escape");
            return false;
        }
        codepoint = 0;
        for (int index = 0; index < 4; ++index)
        {
            const char digit = text[position++];
            codepoint <<= 4;
            if (digit >= '0' && digit <= '9')
            {
                codepoint += digit - '0';
            }
            else if (digit >= 'a' && digit <= 'f')
            {
                codepoint += digit - 'a' + 10;
            }
            else if (digit >= 'A' && digit <= 'F')
            {
                codepoint += digit - 'A' + 10;
            }
            else
            {
                PyErr_SetString(PyExc_ValueError, "invalid cache JSON unicode escape");
                return false;
            }
        }
        return true;
    }

    PyObject* parse_number()
    {
        const std::size_t start = position;
        if (text[position] == '-')
        {
            ++position;
        }
        if (position >= text.size() || !std::isdigit(static_cast<unsigned char>(text[position])))
        {
            PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
            return nullptr;
        }
        if (text[position] == '0')
        {
            ++position;
            if (position < text.size() && std::isdigit(static_cast<unsigned char>(text[position])))
            {
                PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
                return nullptr;
            }
        }
        else
        {
            while (position < text.size() && std::isdigit(static_cast<unsigned char>(text[position])))
            {
                ++position;
            }
        }
        bool is_float = false;
        if (position < text.size() && text[position] == '.')
        {
            is_float = true;
            ++position;
            if (position >= text.size() || !std::isdigit(static_cast<unsigned char>(text[position])))
            {
                PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
                return nullptr;
            }
            while (position < text.size() && std::isdigit(static_cast<unsigned char>(text[position])))
            {
                ++position;
            }
        }
        if (position < text.size() && (text[position] == 'e' || text[position] == 'E'))
        {
            is_float = true;
            ++position;
            if (position < text.size() && (text[position] == '+' || text[position] == '-'))
            {
                ++position;
            }
            if (position >= text.size() || !std::isdigit(static_cast<unsigned char>(text[position])))
            {
                PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
                return nullptr;
            }
            while (position < text.size() && std::isdigit(static_cast<unsigned char>(text[position])))
            {
                ++position;
            }
        }
        const std::string number = text.substr(start, position - start);
        try
        {
            return is_float ? PyFloat_FromDouble(std::stod(number)) : PyLong_FromString(const_cast<char*>(number.c_str()), nullptr, 10);
        }
        catch (const std::exception&)
        {
            PyErr_SetString(PyExc_ValueError, "invalid cache JSON number");
            return nullptr;
        }
    }
};

PyObject* json_load_file(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        Py_RETURN_NONE;
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    const std::string payload = buffer.str();
    JsonParser parser(payload);
    PyObject* result = parser.parse();
    if (result == nullptr)
    {
        PyErr_Clear();
        Py_RETURN_NONE;
    }
    return result;
}

bool json_write_file(const std::filesystem::path& path, PyObject* payload)
{
    std::string data;
    if (!append_json_value(data, payload))
    {
        return false;
    }
    std::filesystem::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    if (!output)
    {
        PyErr_SetFromErrno(PyExc_OSError);
        return false;
    }
    output << data;
    return true;
}

long long source_mtime_ns(PyObject* source_path)
{
    PyObject* stat = PyObject_CallMethod(source_path, "stat", nullptr);
    if (stat == nullptr)
    {
        throw std::runtime_error("could not stat cache source path");
    }
    PyObject* mtime = PyObject_GetAttrString(stat, "st_mtime_ns");
    Py_DECREF(stat);
    if (mtime == nullptr)
    {
        throw std::runtime_error("could not read source mtime");
    }
    const long long result = PyLong_AsLongLong(mtime);
    Py_DECREF(mtime);
    if (PyErr_Occurred())
    {
        throw std::runtime_error("invalid source mtime");
    }
    return result;
}

PyObject* parsed_cache_get_or_parse(PyObject*, PyObject* args)
{
    const char* cache_dir = nullptr;
    const char* cache_name = nullptr;
    PyObject* source_path = nullptr;
    long schema_version = 0;
    const char* resource_type = nullptr;
    PyObject* setting_version = Py_None;
    PyObject* profile_id = Py_None;
    PyObject* parser = nullptr;
    int enabled = 1;
    if (!PyArg_ParseTuple(args, "ssOlsOOOp:parsed_cache_get_or_parse", &cache_dir, &cache_name, &source_path,
                          &schema_version, &resource_type, &setting_version, &profile_id, &parser, &enabled))
    {
        return nullptr;
    }
    if (!PyCallable_Check(parser))
    {
        PyErr_SetString(PyExc_TypeError, "parser must be callable");
        return nullptr;
    }
    if (!enabled)
    {
        return PyObject_CallFunctionObjArgs(parser, source_path, nullptr);
    }

    try
    {
        const std::string source = object_to_string(source_path);
        const long long mtime_ns = source_mtime_ns(source_path);
        const std::string key = parsed_cache_key_string(source, resource_type, setting_version, profile_id);
        const std::filesystem::path cache_path = std::filesystem::path(cache_dir) / cache_name / (key + ".json");

        PyObject* cached_payload = json_load_file(cache_path);
        if (cached_payload == nullptr)
        {
            return nullptr;
        }
        if (cached_payload != Py_None)
        {
            PyObject* validate_args = Py_BuildValue("OsLlsOO", cached_payload, source.c_str(), mtime_ns,
                                                    schema_version, resource_type, setting_version, profile_id);
            PyObject* cached_data = validate_args != nullptr ? parsed_cache_validate_payload(nullptr, validate_args) : nullptr;
            Py_XDECREF(validate_args);
            Py_DECREF(cached_payload);
            if (cached_data == nullptr)
            {
                return nullptr;
            }
            if (cached_data != Py_None)
            {
                return cached_data;
            }
            Py_DECREF(cached_data);
        }
        else
        {
            Py_DECREF(cached_payload);
        }

        PyObject* parsed = PyObject_CallFunctionObjArgs(parser, source_path, nullptr);
        if (parsed == nullptr)
        {
            return nullptr;
        }
        PyObject* payload_args = Py_BuildValue("OsLlsOO", parsed, source.c_str(), mtime_ns,
                                               schema_version, resource_type, setting_version, profile_id);
        PyObject* payload = payload_args != nullptr ? parsed_cache_build_payload(nullptr, payload_args) : nullptr;
        Py_XDECREF(payload_args);
        if (payload == nullptr)
        {
            Py_DECREF(parsed);
            return nullptr;
        }
        const bool wrote = json_write_file(cache_path, payload);
        Py_DECREF(payload);
        if (!wrote)
        {
            Py_DECREF(parsed);
            return nullptr;
        }
        return parsed;
    }
    catch (const std::exception& error)
    {
        PyErr_SetString(PyExc_RuntimeError, error.what());
        return nullptr;
    }
}

PyObject* parsed_cache_invalidate(PyObject*, PyObject* args)
{
    const char* cache_dir = nullptr;
    const char* cache_name = nullptr;
    PyObject* source_path = nullptr;
    const char* resource_type = nullptr;
    PyObject* setting_version = Py_None;
    PyObject* profile_id = Py_None;
    if (!PyArg_ParseTuple(args, "ssOs|OO:parsed_cache_invalidate", &cache_dir, &cache_name, &source_path,
                          &resource_type, &setting_version, &profile_id))
    {
        return nullptr;
    }
    try
    {
        const std::string key = parsed_cache_key_string(object_to_string(source_path), resource_type, setting_version, profile_id);
        const std::filesystem::path cache_path = std::filesystem::path(cache_dir) / cache_name / (key + ".json");
        std::error_code error;
        std::filesystem::remove(cache_path, error);
        Py_RETURN_NONE;
    }
    catch (const std::exception& error)
    {
        PyErr_SetString(PyExc_RuntimeError, error.what());
        return nullptr;
    }
}

PyObject* mesh_metadata(PyObject*, PyObject* args)
{
    PyObject* vertices = nullptr;
    if (!PyArg_ParseTuple(args, "O:mesh_metadata", &vertices))
    {
        return nullptr;
    }

    PyArrayObject* input = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(vertices, NPY_DOUBLE, NPY_ARRAY_IN_ARRAY));
    if (input == nullptr)
    {
        return nullptr;
    }
    if (PyArray_NDIM(input) != 2 || PyArray_DIM(input, 1) < 3)
    {
        Py_DECREF(input);
        PyErr_SetString(PyExc_ValueError, "vertices must be a two-dimensional array with at least three columns");
        return nullptr;
    }

    const npy_intp rows = PyArray_DIM(input, 0);
    const npy_intp columns = PyArray_DIM(input, 1);
    const auto* data = static_cast<const double*>(PyArray_DATA(input));
    double min_values[3] = {std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    double max_values[3] = {-std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
    for (npy_intp row = 0; row < rows; ++row)
    {
        for (npy_intp column = 0; column < 3; ++column)
        {
            const double value = data[row * columns + column];
            min_values[column] = std::min(min_values[column], value);
            max_values[column] = std::max(max_values[column], value);
        }
    }
    if (rows == 0)
    {
        min_values[0] = min_values[1] = min_values[2] = 0.0;
        max_values[0] = max_values[1] = max_values[2] = 0.0;
    }

    PyObject* result = PyDict_New();
    PyObject* vertex_count = PyLong_FromSsize_t(rows);
    PyObject* bounds_min = Py_BuildValue("[ddd]", min_values[0], min_values[1], min_values[2]);
    PyObject* bounds_max = Py_BuildValue("[ddd]", max_values[0], max_values[1], max_values[2]);
    PyDict_SetItemString(result, "vertex_count", vertex_count);
    PyDict_SetItemString(result, "bounds_min", bounds_min);
    PyDict_SetItemString(result, "bounds_max", bounds_max);
    Py_DECREF(vertex_count);
    Py_DECREF(bounds_min);
    Py_DECREF(bounds_max);
    Py_DECREF(input);
    return result;
}

PyObject* build_scene_graph(PyObject*, PyObject* args)
{
    PyObject* entries = nullptr;
    if (!PyArg_ParseTuple(args, "O:build_scene_graph", &entries))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(entries, "entries must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }

    PyObject* children = PyDict_New();
    PyObject* roots = PyList_New(0);
    PyObject* build_plates = PyDict_New();
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* entry = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* id = get_item(entry, "id");
        PyObject* parent = get_item(entry, "parent");
        PyObject* build_plate = get_item(entry, "build_plate");
        if (id == nullptr)
        {
            continue;
        }
        if (parent == nullptr || parent == Py_None)
        {
            PyList_Append(roots, id);
        }
        else
        {
            PyObject* child_list = PyDict_GetItem(children, parent);
            if (child_list == nullptr)
            {
                child_list = PyList_New(0);
                PyDict_SetItem(children, parent, child_list);
                Py_DECREF(child_list);
            }
            PyList_Append(child_list, id);
        }
        if (build_plate != nullptr)
        {
            PyObject* plate_list = PyDict_GetItem(build_plates, build_plate);
            if (plate_list == nullptr)
            {
                plate_list = PyList_New(0);
                PyDict_SetItem(build_plates, build_plate, plate_list);
                Py_DECREF(plate_list);
            }
            PyList_Append(plate_list, id);
        }
    }

    PyObject* result = PyDict_New();
    PyObject* node_count = PyLong_FromSsize_t(size);
    PyDict_SetItemString(result, "node_count", node_count);
    PyDict_SetItemString(result, "root_ids", roots);
    PyDict_SetItemString(result, "children", children);
    PyDict_SetItemString(result, "build_plates", build_plates);
    Py_DECREF(node_count);
    Py_DECREF(roots);
    Py_DECREF(children);
    Py_DECREF(build_plates);
    Py_DECREF(sequence);
    return result;
}

PyObject* filter_build_plate(PyObject*, PyObject* args)
{
    PyObject* entries = nullptr;
    long plate = 0;
    if (!PyArg_ParseTuple(args, "Ol:filter_build_plate", &entries, &plate))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(entries, "entries must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }
    PyObject* result = PyList_New(0);
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* entry = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* visible = get_item(entry, "visible");
        const int is_visible = as_bool(visible, 1);
        if (is_visible < 0)
        {
            Py_DECREF(result);
            Py_DECREF(sequence);
            return nullptr;
        }
        if (as_long(get_item(entry, "build_plate"), -1) == plate && is_visible)
        {
            PyObject* id = get_item(entry, "id");
            if (id != nullptr)
            {
                PyList_Append(result, id);
            }
        }
    }
    Py_DECREF(sequence);
    return result;
}

PyObject* summarize_preview_layers(PyObject*, PyObject* args)
{
    PyObject* layers = nullptr;
    if (!PyArg_ParseTuple(args, "O:summarize_preview_layers", &layers))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(layers, "layers must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }
    Py_ssize_t segment_count = 0;
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* layer = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* segments = get_item(layer, "segments");
        if (segments != nullptr)
        {
            const Py_ssize_t length = PyObject_Length(segments);
            if (length < 0)
            {
                Py_DECREF(sequence);
                return nullptr;
            }
            if (length > 0)
            {
                segment_count += length;
            }
        }
    }
    Py_DECREF(sequence);
    return Py_BuildValue("{s:n,s:n}", "layer_count", size, "segment_count", segment_count);
}

PyObject* resolve_setting(PyObject*, PyObject* args)
{
    PyObject* stacks = nullptr;
    const char* key = nullptr;
    const char* property = nullptr;
    if (!PyArg_ParseTuple(args, "Oss:resolve_setting", &stacks, &key, &property))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(stacks, "stacks must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }
    const std::vector<std::string> order = {"user", "quality_changes", "intent", "quality", "material", "variant", "definition_changes", "definition"};
    for (const std::string& stack_type : order)
    {
        const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
        for (Py_ssize_t index = 0; index < size; ++index)
        {
            PyObject* stack = PySequence_Fast_GET_ITEM(sequence, index);
            if (as_string(get_item(stack, "type")) != stack_type)
            {
                continue;
            }
            PyObject* settings = get_item(stack, "settings");
            PyObject* setting = settings != nullptr && PyDict_Check(settings) ? PyDict_GetItemString(settings, key) : nullptr;
            PyObject* value = setting != nullptr && PyDict_Check(setting) ? PyDict_GetItemString(setting, property) : nullptr;
            if (value != nullptr)
            {
                Py_INCREF(value);
                Py_DECREF(sequence);
                return value;
            }
        }
    }
    Py_DECREF(sequence);
    Py_RETURN_NONE;
}

PyObject* build_backend_plugin_payload(PyObject*, PyObject* args)
{
    PyObject* plugin_objects = nullptr;
    if (!PyArg_ParseTuple(args, "O:build_backend_plugin_payload", &plugin_objects))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(plugin_objects, "backend plugins must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }

    std::vector<PluginEntry> plugins;
    auto cleanup_plugins = [&plugins]() {
        for (PluginEntry& plugin : plugins)
        {
            Py_XDECREF(plugin.slots);
            Py_XDECREF(plugin.address);
            Py_XDECREF(plugin.plugin_name);
            Py_XDECREF(plugin.plugin_version);
        }
    };
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    plugins.reserve(static_cast<std::size_t>(size));
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* plugin_object = PySequence_Fast_GET_ITEM(sequence, index);
        PluginEntry plugin;
        PyObject* id = PyObject_CallMethod(plugin_object, "getId", nullptr);
        PyObject* use = id != nullptr ? PyObject_CallMethod(plugin_object, "usePlugin", nullptr) : nullptr;
        if (id == nullptr || use == nullptr)
        {
            Py_XDECREF(id);
            Py_XDECREF(use);
            cleanup_plugins();
            Py_DECREF(sequence);
            return nullptr;
        }
        plugin.id = as_string(id);
        plugin.use = as_bool(use);
        Py_DECREF(id);
        Py_DECREF(use);
        if (plugin.use < 0)
        {
            cleanup_plugins();
            Py_DECREF(sequence);
            return nullptr;
        }
        plugin.slots = PyObject_CallMethod(plugin_object, "getSupportedSlots", nullptr);
        plugin.address = PyObject_CallMethod(plugin_object, "getAddress", nullptr);
        PyObject* port = PyObject_CallMethod(plugin_object, "getPort", nullptr);
        plugin.plugin_name = PyObject_CallMethod(plugin_object, "getPluginId", nullptr);
        plugin.plugin_version = PyObject_CallMethod(plugin_object, "getVersion", nullptr);
        if (plugin.slots == nullptr || plugin.address == nullptr || port == nullptr || plugin.plugin_name == nullptr || plugin.plugin_version == nullptr)
        {
            Py_XDECREF(port);
            Py_XDECREF(plugin.slots);
            Py_XDECREF(plugin.address);
            Py_XDECREF(plugin.plugin_name);
            Py_XDECREF(plugin.plugin_version);
            cleanup_plugins();
            Py_DECREF(sequence);
            return nullptr;
        }
        plugin.port = as_long(port);
        Py_DECREF(port);
        plugins.push_back(plugin);
    }
    std::sort(plugins.begin(), plugins.end(), [](const PluginEntry& left, const PluginEntry& right) { return left.id < right.id; });

    PyObject* result = PyList_New(0);
    if (result == nullptr)
    {
        cleanup_plugins();
        Py_DECREF(sequence);
        return nullptr;
    }
    for (const PluginEntry& plugin : plugins)
    {
        if (!plugin.use || plugin.slots == nullptr)
        {
            continue;
        }
        PyObject* slots = PySequence_Fast(plugin.slots, "slots must be a sequence");
        if (slots == nullptr)
        {
            Py_DECREF(result);
            cleanup_plugins();
            Py_DECREF(sequence);
            return nullptr;
        }
        const Py_ssize_t slot_count = PySequence_Fast_GET_SIZE(slots);
        for (Py_ssize_t slot_index = 0; slot_index < slot_count; ++slot_index)
        {
            PyObject* payload = PyDict_New();
            PyObject* port = PyLong_FromLong(plugin.port);
            PyDict_SetItemString(payload, "id", PySequence_Fast_GET_ITEM(slots, slot_index));
            PyDict_SetItemString(payload, "address", plugin.address != nullptr ? plugin.address : Py_None);
            PyDict_SetItemString(payload, "port", port);
            PyDict_SetItemString(payload, "plugin_name", plugin.plugin_name != nullptr ? plugin.plugin_name : Py_None);
            PyDict_SetItemString(payload, "plugin_version", plugin.plugin_version != nullptr ? plugin.plugin_version : Py_None);
            Py_DECREF(port);
            PyList_Append(result, payload);
            Py_DECREF(payload);
        }
        Py_DECREF(slots);
    }
    cleanup_plugins();
    Py_DECREF(sequence);
    return result;
}

PyObject* append_backend_plugin_messages(PyObject*, PyObject* args)
{
    PyObject* slice_message = nullptr;
    PyObject* plugin_objects = nullptr;
    if (!PyArg_ParseTuple(args, "OO:append_backend_plugin_messages", &slice_message, &plugin_objects))
    {
        return nullptr;
    }

    PyObject* payload_args = Py_BuildValue("(O)", plugin_objects);
    PyObject* payloads = payload_args != nullptr ? build_backend_plugin_payload(nullptr, payload_args) : nullptr;
    Py_XDECREF(payload_args);
    if (payloads == nullptr)
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(payloads, "backend plugin payloads must be a sequence");
    Py_DECREF(payloads);
    if (sequence == nullptr)
    {
        return nullptr;
    }

    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* payload = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* plugin_message = PyObject_CallMethod(slice_message, "addRepeatedMessage", "s", "engine_plugins");
        if (plugin_message == nullptr)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        if (PyObject_SetAttrString(plugin_message, "id", get_item(payload, "id")) < 0 ||
            PyObject_SetAttrString(plugin_message, "address", get_item(payload, "address")) < 0 ||
            PyObject_SetAttrString(plugin_message, "port", get_item(payload, "port")) < 0 ||
            PyObject_SetAttrString(plugin_message, "plugin_name", get_item(payload, "plugin_name")) < 0 ||
            PyObject_SetAttrString(plugin_message, "plugin_version", get_item(payload, "plugin_version")) < 0)
        {
            Py_DECREF(plugin_message);
            Py_DECREF(sequence);
            return nullptr;
        }
        Py_DECREF(plugin_message);
    }
    Py_DECREF(sequence);
    Py_RETURN_NONE;
}

PyObject* build_slicing_vertices(PyObject*, PyObject* args)
{
    PyObject* vertices = nullptr;
    PyObject* rot_scale = nullptr;
    PyObject* translate = nullptr;
    PyObject* indices = Py_None;
    if (!PyArg_ParseTuple(args, "OOO|O:build_slicing_vertices", &vertices, &rot_scale, &translate, &indices))
    {
        return nullptr;
    }

    PyArrayObject* vertex_array = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(vertices, NPY_FLOAT, NPY_ARRAY_IN_ARRAY | NPY_ARRAY_FORCECAST));
    PyArrayObject* rot_array = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(rot_scale, NPY_FLOAT, NPY_ARRAY_IN_ARRAY | NPY_ARRAY_FORCECAST));
    PyArrayObject* translate_array = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(translate, NPY_FLOAT, NPY_ARRAY_IN_ARRAY | NPY_ARRAY_FORCECAST));
    PyArrayObject* index_array = nullptr;
    if (indices != Py_None)
    {
        index_array = reinterpret_cast<PyArrayObject*>(PyArray_FROM_OTF(indices, NPY_INTP, NPY_ARRAY_IN_ARRAY));
    }
    if (vertex_array == nullptr || rot_array == nullptr || translate_array == nullptr || (indices != Py_None && index_array == nullptr))
    {
        Py_XDECREF(vertex_array);
        Py_XDECREF(rot_array);
        Py_XDECREF(translate_array);
        Py_XDECREF(index_array);
        return nullptr;
    }
    if (PyArray_NDIM(vertex_array) != 2 || PyArray_DIM(vertex_array, 1) != 3 ||
        PyArray_NDIM(rot_array) != 2 || PyArray_DIM(rot_array, 0) != 3 || PyArray_DIM(rot_array, 1) != 3 ||
        PyArray_SIZE(translate_array) != 3)
    {
        Py_DECREF(vertex_array);
        Py_DECREF(rot_array);
        Py_DECREF(translate_array);
        Py_XDECREF(index_array);
        PyErr_SetString(PyExc_ValueError, "invalid slicing vertex inputs");
        return nullptr;
    }

    const npy_intp output_rows = index_array != nullptr ? PyArray_SIZE(index_array) : PyArray_DIM(vertex_array, 0);
    npy_intp output_shape[2] = {output_rows, 3};
    PyObject* result = PyArray_SimpleNew(2, output_shape, NPY_FLOAT);
    if (result == nullptr)
    {
        Py_DECREF(vertex_array);
        Py_DECREF(rot_array);
        Py_DECREF(translate_array);
        Py_XDECREF(index_array);
        return nullptr;
    }

    const auto* vertex_data = static_cast<const float*>(PyArray_DATA(vertex_array));
    const auto* rot_data = static_cast<const float*>(PyArray_DATA(rot_array));
    const auto* translate_data = static_cast<const float*>(PyArray_DATA(translate_array));
    const auto* index_data = index_array != nullptr ? static_cast<const npy_intp*>(PyArray_DATA(index_array)) : nullptr;
    auto* output_data = static_cast<float*>(PyArray_DATA(reinterpret_cast<PyArrayObject*>(result)));
    const npy_intp vertex_columns = PyArray_DIM(vertex_array, 1);
    for (npy_intp row = 0; row < output_rows; ++row)
    {
        const npy_intp source_row = index_data != nullptr ? index_data[row] : row;
        if (source_row < 0 || source_row >= PyArray_DIM(vertex_array, 0))
        {
            Py_DECREF(result);
            Py_DECREF(vertex_array);
            Py_DECREF(rot_array);
            Py_DECREF(translate_array);
            Py_XDECREF(index_array);
            PyErr_SetString(PyExc_IndexError, "slicing vertex index out of range");
            return nullptr;
        }
        const float* source = vertex_data + source_row * vertex_columns;
        const float transformed_x = source[0] * rot_data[0] + source[1] * rot_data[3] + source[2] * rot_data[6] + translate_data[0];
        const float transformed_y = source[0] * rot_data[1] + source[1] * rot_data[4] + source[2] * rot_data[7] + translate_data[1];
        const float transformed_z = source[0] * rot_data[2] + source[1] * rot_data[5] + source[2] * rot_data[8] + translate_data[2];
        output_data[row * 3] = transformed_x;
        output_data[row * 3 + 1] = -transformed_z;
        output_data[row * 3 + 2] = transformed_y;
    }

    Py_DECREF(vertex_array);
    Py_DECREF(rot_array);
    Py_DECREF(translate_array);
    Py_XDECREF(index_array);
    return result;
}

bool parse_numbered_name(const std::string& name, std::string& original_name, long& index)
{
    if (name.size() < 4 || name.back() != ')')
    {
        original_name = name;
        index = 0;
        return false;
    }
    const std::size_t open = name.rfind('(');
    if (open == std::string::npos || open == 0 || open + 1 >= name.size() - 1)
    {
        original_name = name;
        index = 0;
        return false;
    }
    const std::string digits = name.substr(open + 1, name.size() - open - 2);
    if (!std::all_of(digits.begin(), digits.end(), [](char value) { return value >= '0' && value <= '9'; }))
    {
        original_name = name;
        index = 0;
        return false;
    }
    try
    {
        original_name = name.substr(0, open);
        index = std::stol(digits);
        return true;
    }
    catch (const std::exception&)
    {
        original_name = name;
        index = 0;
        return false;
    }
}

bool parse_long_digits(const std::string& digits, long& value)
{
    if (digits.empty() || !std::all_of(digits.begin(), digits.end(), [](char character) { return character >= '0' && character <= '9'; }))
    {
        return false;
    }
    try
    {
        value = std::stol(digits);
        return true;
    }
    catch (const std::exception&)
    {
        return false;
    }
}

long support_settings_count(PyObject* stack)
{
    PyObject* top = PyObject_CallMethod(stack, "getTop", nullptr);
    if (top == nullptr)
    {
        return -1;
    }
    PyObject* keys = PyObject_CallMethod(top, "getAllKeys", nullptr);
    if (keys == nullptr)
    {
        Py_DECREF(top);
        return -1;
    }
    PyObject* sequence = PySequence_Fast(keys, "setting keys must be a sequence");
    Py_DECREF(keys);
    if (sequence == nullptr)
    {
        Py_DECREF(top);
        return -1;
    }
    long count = 0;
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* key = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* instance = PyObject_CallMethod(top, "getInstance", "O", key);
        if (instance == nullptr)
        {
            Py_DECREF(sequence);
            Py_DECREF(top);
            return -1;
        }
        PyObject* definition = PyObject_GetAttrString(instance, "definition");
        Py_DECREF(instance);
        if (definition == nullptr)
        {
            Py_DECREF(sequence);
            Py_DECREF(top);
            return -1;
        }
        PyObject* is_ancestor = PyObject_CallMethod(definition, "isAncestor", "s", "support");
        Py_DECREF(definition);
        if (is_ancestor == nullptr)
        {
            Py_DECREF(sequence);
            Py_DECREF(top);
            return -1;
        }
        const int result = PyObject_IsTrue(is_ancestor);
        Py_DECREF(is_ancestor);
        if (result < 0)
        {
            Py_DECREF(sequence);
            Py_DECREF(top);
            return -1;
        }
        if (result)
        {
            ++count;
        }
    }
    Py_DECREF(sequence);
    Py_DECREF(top);
    return count;
}

PyObject* build_objects_model_entries_from_raw(PyObject* entries, const char* group_prefix, int user_defined_print_order,
                                               PyObject* print_order_initializer)
{
    PyObject* sequence = PySequence_Fast(entries, "entries must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }

    std::vector<ObjectModelEntry> handled;
    std::map<std::string, ObjectNameInfo> names;
    std::vector<std::string> name_order;
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    handled.reserve(static_cast<std::size_t>(size));
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* item = PySequence_Fast_GET_ITEM(sequence, index);
        ObjectModelEntry entry;
        entry.node = get_item(item, "node");
        entry.name = as_string(get_item(item, "name"));
        const int is_group = as_bool(get_item(item, "is_group"));
        const int is_sliceable = as_bool(get_item(item, "is_sliceable"));
        const int parent_is_group = as_bool(get_item(item, "parent_is_group"));
        const int filter_current_plate = as_bool(get_item(item, "filter_current_build_plate"));
        if (is_group < 0 || is_sliceable < 0 || parent_is_group < 0 || filter_current_plate < 0)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        entry.is_group = is_group == 1;
        entry.is_sliceable = is_sliceable == 1;
        entry.parent_is_group = parent_is_group == 1;
        entry.filter_current_plate = filter_current_plate == 1;
        entry.build_plate_object = none_for_optional(get_item(item, "buildplate_number"));
        entry.build_plate = as_long(entry.build_plate_object);
        entry.active_build_plate = as_long(get_item(item, "active_buildplate_number"));
        const int selected = as_bool(get_item(item, "selected"));
        const int outside_build_area = as_bool(get_item(item, "outside_build_area"));
        if (selected < 0 || outside_build_area < 0)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        entry.selected = selected == 1;
        entry.outside_build_area = outside_build_area == 1;
        entry.stack = none_for_optional(get_item(item, "stack"));
        const int anti_overhang = as_bool(get_item(item, "anti_overhang"));
        const int support_mesh = as_bool(get_item(item, "support_mesh"));
        const int cutting_mesh = as_bool(get_item(item, "cutting_mesh"));
        const int infill_mesh = as_bool(get_item(item, "infill_mesh"));
        if (anti_overhang < 0 || support_mesh < 0 || cutting_mesh < 0 || infill_mesh < 0)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        entry.anti_overhang = anti_overhang == 1;
        entry.support_mesh = support_mesh == 1;
        entry.cutting_mesh = cutting_mesh == 1;
        entry.infill_mesh = infill_mesh == 1;
        entry.extruder_position = none_for_optional(get_item(item, "extruder_position"));
        entry.print_order = as_long(get_item(item, "print_order"));
        entry.discovery_index = as_long(get_item(item, "discovery_index"), index);
        int build_plate_matches = 0;
        if (entry.build_plate_object != Py_None)
        {
            build_plate_matches = object_equals_long(entry.build_plate_object, entry.active_build_plate);
            if (build_plate_matches < 0)
            {
                Py_DECREF(sequence);
                return nullptr;
            }
        }
        if (entry.node == nullptr || (!entry.is_sliceable && !entry.is_group) || entry.parent_is_group ||
            (entry.filter_current_plate && !build_plate_matches))
        {
            continue;
        }

        bool name_handled_as_group = false;
        bool force_rename = false;
        std::string original_name;
        long name_index = 0;
        if (entry.is_group)
        {
            original_name = group_prefix;
            if (starts_with(entry.name, group_prefix))
            {
                const std::size_t marker = entry.name.rfind('#');
                if (marker != std::string::npos && parse_long_digits(entry.name.substr(marker + 1), name_index))
                {
                    name_handled_as_group = true;
                }
            }
            else if (entry.name.empty())
            {
                force_rename = true;
                name_handled_as_group = true;
            }
        }
        if (!entry.is_group || !name_handled_as_group)
        {
            parse_numbered_name(entry.name, original_name, name_index);
        }
        handled.push_back(entry);
        ObjectModelEntry* stored = &handled.back();
        if (names.find(original_name) == names.end())
        {
            name_order.push_back(original_name);
            names[original_name].is_group = entry.is_group;
        }
        ObjectNameInfo& info = names[original_name];
        if (!force_rename && info.indexed.find(name_index) == info.indexed.end())
        {
            info.indexed[name_index] = stored;
        }
        else
        {
            info.rename.push_back(stored);
        }
    }

    std::vector<ObjectModelEntry*> all_nodes;
    long model_order = 0;
    for (const std::string& ordered_name : name_order)
    {
        ObjectNameInfo& name_info = names[ordered_name];
        for (auto& indexed_pair : name_info.indexed)
        {
            indexed_pair.second->model_order = model_order++;
            all_nodes.push_back(indexed_pair.second);
        }
        long current_index = 0;
        for (ObjectModelEntry* entry : name_info.rename)
        {
            ++current_index;
            while (name_info.indexed.find(current_index) != name_info.indexed.end())
            {
                ++current_index;
            }
            entry->name = name_info.is_group ? ordered_name + "#" + std::to_string(current_index) :
                ordered_name + "(" + std::to_string(current_index) + ")";
            PyObject* rename_result = PyObject_CallMethod(entry->node, "setName", "s", entry->name.c_str());
            if (rename_result == nullptr)
            {
                Py_DECREF(sequence);
                return nullptr;
            }
            Py_DECREF(rename_result);
            entry->model_order = model_order++;
            all_nodes.push_back(entry);
        }
    }

    if (user_defined_print_order && print_order_initializer != Py_None)
    {
        PyObject* handled_nodes = PyList_New(0);
        if (handled_nodes == nullptr)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        std::vector<ObjectModelEntry*> initialization_nodes = all_nodes;
        std::sort(initialization_nodes.begin(), initialization_nodes.end(), [](const auto* left, const auto* right) {
            return left->model_order < right->model_order;
        });
        for (const ObjectModelEntry* entry : initialization_nodes)
        {
            if (PyList_Append(handled_nodes, entry->node) < 0)
            {
                Py_DECREF(handled_nodes);
                Py_DECREF(sequence);
                return nullptr;
            }
        }
        PyObject* initialized = PyObject_CallFunctionObjArgs(print_order_initializer, handled_nodes, nullptr);
        Py_DECREF(handled_nodes);
        if (initialized == nullptr)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        Py_DECREF(initialized);
        for (ObjectModelEntry* entry : all_nodes)
        {
            PyObject* print_order = PyObject_GetAttrString(entry->node, "printOrder");
            if (print_order == nullptr)
            {
                Py_DECREF(sequence);
                return nullptr;
            }
            entry->print_order = as_long(print_order);
            Py_DECREF(print_order);
        }
    }

    std::sort(all_nodes.begin(), all_nodes.end(), [user_defined_print_order](const auto* left, const auto* right) {
        if (!user_defined_print_order)
        {
            return left->name < right->name;
        }
        return left->print_order == right->print_order ? left->model_order < right->model_order : left->print_order < right->print_order;
    });

    PyObject* result = PyList_New(0);
    for (ObjectModelEntry* entry : all_nodes)
    {
        std::string mesh_type;
        long settings_count = 0;
        if (entry->stack != Py_None)
        {
            PyObject* top = PyObject_CallMethod(entry->stack, "getTop", nullptr);
            if (top == nullptr)
            {
                Py_DECREF(result);
                Py_DECREF(sequence);
                return nullptr;
            }
            PyObject* count = PyObject_CallMethod(top, "getNumInstances", nullptr);
            Py_DECREF(top);
            if (count == nullptr)
            {
                Py_DECREF(result);
                Py_DECREF(sequence);
                return nullptr;
            }
            settings_count = PyLong_AsLong(count);
            Py_DECREF(count);
            if (PyErr_Occurred())
            {
                Py_DECREF(result);
                Py_DECREF(sequence);
                return nullptr;
            }
            if (entry->anti_overhang)
            {
                mesh_type = "anti_overhang_mesh";
                settings_count = 0;
            }
            else if (entry->support_mesh)
            {
                mesh_type = "support_mesh";
                settings_count -= 1;
                if (settings_count > 0)
                {
                    settings_count = support_settings_count(entry->stack);
                    if (settings_count < 0)
                    {
                        Py_DECREF(result);
                        Py_DECREF(sequence);
                        return nullptr;
                    }
                }
            }
            else if (entry->cutting_mesh)
            {
                mesh_type = "cutting_mesh";
                settings_count -= 1;
            }
            else if (entry->infill_mesh)
            {
                mesh_type = "infill_mesh";
                settings_count -= 1;
            }
        }

        long extruder_number = entry->extruder_position == Py_None ? -1 : as_long(entry->extruder_position, -1);
        if (entry->anti_overhang || entry->is_group)
        {
            extruder_number = -1;
        }
        const std::string display_name = user_defined_print_order ? std::to_string(entry->print_order) + ". " + entry->name : entry->name;
        PyObject* row = PyDict_New();
        PyObject* name = PyUnicode_FromString(display_name.c_str());
        PyObject* selected = PyBool_FromLong(entry->selected);
        PyObject* outside = PyBool_FromLong(entry->outside_build_area);
        PyObject* build_plate = entry->build_plate_object;
        Py_INCREF(build_plate);
        PyObject* extruder = PyLong_FromLong(extruder_number);
        PyObject* settings = PyLong_FromLong(settings_count);
        PyObject* mesh = PyUnicode_FromString(mesh_type.c_str());
        if (row == nullptr || name == nullptr || selected == nullptr || outside == nullptr || build_plate == nullptr ||
            extruder == nullptr || settings == nullptr || mesh == nullptr)
        {
            Py_XDECREF(row);
            Py_XDECREF(name);
            Py_XDECREF(selected);
            Py_XDECREF(outside);
            Py_XDECREF(build_plate);
            Py_XDECREF(extruder);
            Py_XDECREF(settings);
            Py_XDECREF(mesh);
            Py_DECREF(result);
            Py_DECREF(sequence);
            return nullptr;
        }
        PyDict_SetItemString(row, "name", name);
        PyDict_SetItemString(row, "selected", selected);
        PyDict_SetItemString(row, "outside_build_area", outside);
        PyDict_SetItemString(row, "buildplate_number", build_plate);
        PyDict_SetItemString(row, "extruder_number", extruder);
        PyDict_SetItemString(row, "per_object_settings_count", settings);
        PyDict_SetItemString(row, "mesh_type", mesh);
        PyDict_SetItemString(row, "node", entry->node);
        Py_DECREF(name);
        Py_DECREF(selected);
        Py_DECREF(outside);
        Py_DECREF(build_plate);
        Py_DECREF(extruder);
        Py_DECREF(settings);
        Py_DECREF(mesh);
        PyList_Append(result, row);
        Py_DECREF(row);
    }
    Py_DECREF(sequence);
    return result;
}

PyObject* call_node_method(PyObject* node, const char* method)
{
    return PyObject_CallMethod(node, method, nullptr);
}

PyObject* call_node_decoration(PyObject* node, const char* decoration)
{
    return PyObject_CallMethod(node, "callDecoration", "s", decoration);
}

int set_dict_item_steals(PyObject* dict, const char* key, PyObject* value)
{
    if (value == nullptr)
    {
        return -1;
    }
    const int result = PyDict_SetItemString(dict, key, value);
    Py_DECREF(value);
    return result;
}

PyObject* build_objects_model_entries_from_nodes(PyObject*, PyObject* args)
{
    PyObject* nodes = nullptr;
    const char* group_prefix = nullptr;
    long active_build_plate = 0;
    int filter_current_build_plate = 0;
    int user_defined_print_order = 0;
    PyObject* selection_checker = nullptr;
    PyObject* print_order_initializer = Py_None;
    if (!PyArg_ParseTuple(args, "OslppO|O:build_objects_model_entries_from_nodes", &nodes, &group_prefix, &active_build_plate,
                          &filter_current_build_plate, &user_defined_print_order, &selection_checker, &print_order_initializer))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(nodes, "nodes must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }
    PyObject* raw_entries = PyList_New(0);
    if (raw_entries == nullptr)
    {
        Py_DECREF(sequence);
        return nullptr;
    }

    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* node = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* parent = call_node_method(node, "getParent");
        if (parent == nullptr)
        {
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        PyObject* is_group = call_node_decoration(node, "isGroup");
        if (is_group == nullptr)
        {
            Py_DECREF(parent);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        PyObject* is_sliceable = call_node_decoration(node, "isSliceable");
        if (is_sliceable == nullptr)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        PyObject* parent_is_group = (parent != Py_None) ? call_node_decoration(parent, "isGroup") : PyBool_FromLong(0);
        if (parent_is_group == nullptr)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(is_sliceable);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        const int is_group_value = as_bool(is_group);
        const int is_sliceable_value = as_bool(is_sliceable);
        const int parent_is_group_value = as_bool(parent_is_group);
        if (is_group_value < 0 || is_sliceable_value < 0 || parent_is_group_value < 0)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(is_sliceable);
            Py_DECREF(parent_is_group);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        if ((!is_sliceable_value && !is_group_value) || parent_is_group_value)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(is_sliceable);
            Py_DECREF(parent_is_group);
            continue;
        }
        PyObject* build_plate = call_node_decoration(node, "getBuildPlateNumber");
        if (build_plate == nullptr)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(is_sliceable);
            Py_DECREF(parent_is_group);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        int build_plate_matches = 0;
        if (build_plate != Py_None)
        {
            build_plate_matches = object_equals_long(build_plate, active_build_plate);
            if (build_plate_matches < 0)
            {
                Py_DECREF(parent);
                Py_DECREF(is_group);
                Py_DECREF(is_sliceable);
                Py_DECREF(parent_is_group);
                Py_DECREF(build_plate);
                Py_DECREF(raw_entries);
                Py_DECREF(sequence);
                return nullptr;
            }
        }
        if (filter_current_build_plate && !build_plate_matches)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(is_sliceable);
            Py_DECREF(parent_is_group);
            Py_DECREF(build_plate);
            continue;
        }
        PyObject* selected = PyObject_CallFunctionObjArgs(selection_checker, node, nullptr);
        if (selected == nullptr)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(is_sliceable);
            Py_DECREF(parent_is_group);
            Py_DECREF(build_plate);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        PyObject* outside_method = PyObject_GetAttrString(node, "isOutsideBuildArea");
        PyObject* outside = nullptr;
        if (outside_method == nullptr)
        {
            if (!PyErr_ExceptionMatches(PyExc_AttributeError))
            {
                Py_DECREF(parent);
                Py_DECREF(is_group);
                Py_DECREF(is_sliceable);
                Py_DECREF(parent_is_group);
                Py_DECREF(build_plate);
                Py_DECREF(selected);
                Py_DECREF(raw_entries);
                Py_DECREF(sequence);
                return nullptr;
            }
            PyErr_Clear();
            outside = PyBool_FromLong(0);
        }
        else
        {
            outside = PyObject_CallFunctionObjArgs(outside_method, nullptr);
            Py_DECREF(outside_method);
        }
        if (outside == nullptr)
        {
            Py_DECREF(parent);
            Py_DECREF(is_group);
            Py_DECREF(is_sliceable);
            Py_DECREF(parent_is_group);
            Py_DECREF(build_plate);
            Py_DECREF(selected);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        PyObject* raw = PyDict_New();
        if (raw == nullptr)
        {
            Py_XDECREF(raw);
            Py_XDECREF(parent);
            Py_XDECREF(is_group);
            Py_XDECREF(is_sliceable);
            Py_XDECREF(selected);
            Py_XDECREF(outside);
            Py_XDECREF(parent_is_group);
            Py_XDECREF(build_plate);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        if (PyDict_SetItemString(raw, "node", node) < 0 ||
            set_dict_item_steals(raw, "name", call_node_method(node, "getName")) < 0 ||
            set_dict_item_steals(raw, "is_group", is_group) < 0 ||
            set_dict_item_steals(raw, "is_sliceable", is_sliceable) < 0 ||
            set_dict_item_steals(raw, "parent_is_group", parent_is_group) < 0 ||
            set_dict_item_steals(raw, "filter_current_build_plate", PyBool_FromLong(filter_current_build_plate)) < 0 ||
            set_dict_item_steals(raw, "buildplate_number", build_plate) < 0 ||
            set_dict_item_steals(raw, "active_buildplate_number", PyLong_FromLong(active_build_plate)) < 0 ||
            set_dict_item_steals(raw, "selected", selected) < 0 ||
            set_dict_item_steals(raw, "outside_build_area", outside) < 0 ||
            set_dict_item_steals(raw, "stack", call_node_decoration(node, "getStack")) < 0 ||
            set_dict_item_steals(raw, "anti_overhang", call_node_decoration(node, "isAntiOverhangMesh")) < 0 ||
            set_dict_item_steals(raw, "support_mesh", call_node_decoration(node, "isSupportMesh")) < 0 ||
            set_dict_item_steals(raw, "cutting_mesh", call_node_decoration(node, "isCuttingMesh")) < 0 ||
            set_dict_item_steals(raw, "infill_mesh", call_node_decoration(node, "isInfillMesh")) < 0 ||
            set_dict_item_steals(raw, "extruder_position", call_node_decoration(node, "getActiveExtruderPosition")) < 0 ||
            set_dict_item_steals(raw, "print_order", PyLong_FromLong(0)) < 0 ||
            set_dict_item_steals(raw, "discovery_index", PyLong_FromSsize_t(index)) < 0)
        {
            Py_DECREF(raw);
            Py_DECREF(parent);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        Py_DECREF(parent);
        if (PyList_Append(raw_entries, raw) < 0)
        {
            Py_DECREF(raw);
            Py_DECREF(raw_entries);
            Py_DECREF(sequence);
            return nullptr;
        }
        Py_DECREF(raw);
    }

    PyObject* result = build_objects_model_entries_from_raw(raw_entries, group_prefix, user_defined_print_order, print_order_initializer);
    Py_DECREF(raw_entries);
    Py_DECREF(sequence);
    return result;
}

PyObject* sort_visibility_presets(PyObject*, PyObject* args)
{
    PyObject* presets_object = nullptr;
    if (!PyArg_ParseTuple(args, "O:sort_visibility_presets", &presets_object))
    {
        return nullptr;
    }
    PyObject* sequence = PySequence_Fast(presets_object, "presets must be a sequence");
    if (sequence == nullptr)
    {
        return nullptr;
    }
    std::vector<PresetEntry> presets;
    const Py_ssize_t size = PySequence_Fast_GET_SIZE(sequence);
    presets.reserve(static_cast<std::size_t>(size));
    for (Py_ssize_t index = 0; index < size; ++index)
    {
        PyObject* preset = PySequence_Fast_GET_ITEM(sequence, index);
        PyObject* weight = PyObject_GetAttrString(preset, "weight");
        if (weight == nullptr)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        const long weight_value = PyLong_AsLong(weight);
        Py_DECREF(weight);
        if (PyErr_Occurred())
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        PyObject* preset_id = PyObject_GetAttrString(preset, "presetId");
        if (preset_id == nullptr)
        {
            Py_DECREF(sequence);
            return nullptr;
        }
        const char* preset_id_text = PyUnicode_AsUTF8(preset_id);
        if (preset_id_text == nullptr)
        {
            Py_DECREF(preset_id);
            Py_DECREF(sequence);
            return nullptr;
        }
        presets.push_back({index, weight_value, preset_id_text, preset});
        Py_DECREF(preset_id);
    }
    std::sort(presets.begin(), presets.end(), [](const PresetEntry& left, const PresetEntry& right) {
        return left.weight == right.weight ? left.preset_id < right.preset_id : left.weight < right.weight;
    });
    PyObject* result = PyList_New(0);
    if (result == nullptr)
    {
        Py_DECREF(sequence);
        return nullptr;
    }
    for (const PresetEntry& preset : presets)
    {
        if (PyList_Append(result, preset.object) < 0)
        {
            Py_DECREF(result);
            Py_DECREF(sequence);
            return nullptr;
        }
    }
    Py_DECREF(sequence);
    return result;
}

PyObject* plugin_api_descriptor(PyObject*, PyObject*)
{
    return Py_BuildValue("{s:s,s:O,s:O,s:s}",
                         "abi", "cura.native.plugin.v1",
                         "python_plugins_required", Py_False,
                         "legacy_python_plugins_supported", Py_True,
                         "registration", "side_by_side");
}

PyObject* bridge_event(PyObject*, PyObject* args)
{
    const char* name = nullptr;
    PyObject* payload = Py_None;
    if (!PyArg_ParseTuple(args, "s|O:bridge_event", &name, &payload))
    {
        return nullptr;
    }
    if (!is_plugin_translation_name(name))
    {
        PyErr_SetString(PyExc_ValueError, "native event bridge is limited to Marketplace or third-party plugin translation events");
        return nullptr;
    }
    return Py_BuildValue("{s:s,s:s,s:O,s:O}", "event", name, "thread_affinity", "python_qt_main_thread", "payload", payload, "handled", Py_True);
}

PyObject* wrap_native_handle(PyObject*, PyObject* args)
{
    const char* kind = nullptr;
    PyObject* identifier = nullptr;
    if (!PyArg_ParseTuple(args, "sO:wrap_native_handle", &kind, &identifier))
    {
        return nullptr;
    }
    if (!is_plugin_translation_kind(kind))
    {
        PyErr_SetString(PyExc_ValueError, "native handle wrappers are limited to Marketplace or third-party plugin translation");
        return nullptr;
    }
    return Py_BuildValue("{s:s,s:O,s:s}", "kind", kind, "id", identifier, "owner", "native_core");
}

PyMethodDef methods[] = {
    {"mesh_metadata", mesh_metadata, METH_VARARGS, "Return native mesh metadata for a vertex array."},
    {"build_scene_graph", build_scene_graph, METH_VARARGS, "Build native scene hierarchy and build-plate indexes."},
    {"filter_build_plate", filter_build_plate, METH_VARARGS, "Filter visible node ids for a build plate."},
    {"summarize_preview_layers", summarize_preview_layers, METH_VARARGS, "Summarize preview layer data."},
    {"resolve_setting", resolve_setting, METH_VARARGS, "Resolve a setting from fixed Cura stack precedence."},
    {"build_backend_plugin_payload", build_backend_plugin_payload, METH_VARARGS, "Build sorted CuraEngine backend plugin payloads."},
    {"append_backend_plugin_messages", append_backend_plugin_messages, METH_VARARGS, "Append sorted CuraEngine backend plugin messages."},
    {"build_slicing_vertices", build_slicing_vertices, METH_VARARGS, "Build transformed and flattened CuraEngine object vertices."},
    {"build_objects_model_entries_from_nodes", build_objects_model_entries_from_nodes, METH_VARARGS, "Build ObjectsModel entries from scene nodes with native filtering and summarizing."},
    {"parsed_cache_key", parsed_cache_key, METH_VARARGS, "Build the native parsed-data cache key."},
    {"parsed_cache_validate_payload", parsed_cache_validate_payload, METH_VARARGS, "Validate native parsed-data cache metadata and return cached data."},
    {"parsed_cache_build_payload", parsed_cache_build_payload, METH_VARARGS, "Build a native parsed-data cache payload."},
    {"parsed_cache_get_or_parse", parsed_cache_get_or_parse, METH_VARARGS, "Read, validate, populate, and write parsed-data cache entries."},
    {"parsed_cache_invalidate", parsed_cache_invalidate, METH_VARARGS, "Invalidate a parsed-data cache entry."},
    {"sort_visibility_presets", sort_visibility_presets, METH_VARARGS, "Sort UI visibility presets by native model order."},
    {"plugin_api_descriptor", plugin_api_descriptor, METH_NOARGS, "Return the native plugin API descriptor."},
    {"bridge_event", bridge_event, METH_VARARGS, "Bridge a native event to the Python/Qt thread boundary."},
    {"wrap_native_handle", wrap_native_handle, METH_VARARGS, "Return a native-backed compatibility wrapper handle."},
    {nullptr, nullptr, 0, nullptr}
};

PyModuleDef module = {
    PyModuleDef_HEAD_INIT,
    "_cura_native_core",
    "Cura native data core",
    -1,
    methods
};
}

PyMODINIT_FUNC PyInit__cura_native_core()
{
    import_array();
    return PyModule_Create(&module);
}
