#pragma once

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json.hpp>

namespace sp::api {

using Json = nlohmann::json;

// Client sent a structurally or semantically invalid request -> HTTP 400.
class ValidationError : public std::runtime_error {
 public:
  ValidationError(std::string field, const std::string& message)
      : std::runtime_error(field.empty() ? message : field + ": " + message),
        field_(std::move(field)),
        message_(message) {}

  [[nodiscard]] const std::string& field() const noexcept { return field_; }
  [[nodiscard]] const std::string& message() const noexcept { return message_; }

 private:
  std::string field_;
  std::string message_;
};

// Typed access to a JSON object that reports errors with the full field path
// (e.g. "graph.edges[3].weight").
class JsonReader {
 public:
  JsonReader(const Json& json, std::string path) : json_(json), path_(std::move(path)) {
    if (!json_.is_object()) {
      throw ValidationError(path_, "must be a JSON object");
    }
  }

  [[nodiscard]] bool has(std::string_view key) const {
    return json_.contains(key) && !json_.at(key).is_null();
  }

  template <typename T>
  [[nodiscard]] T required(std::string_view key) const {
    if (!has(key)) {
      throw ValidationError(fieldPath(key), "is required");
    }
    return convert<T>(json_.at(key), fieldPath(key));
  }

  template <typename T>
  [[nodiscard]] T optional(std::string_view key, T fallback) const {
    return has(key) ? convert<T>(json_.at(key), fieldPath(key)) : fallback;
  }

  [[nodiscard]] JsonReader object(std::string_view key) const {
    if (!has(key)) {
      throw ValidationError(fieldPath(key), "is required");
    }
    return JsonReader(json_.at(key), fieldPath(key));
  }

  [[nodiscard]] const Json& array(std::string_view key) const {
    if (!has(key)) {
      throw ValidationError(fieldPath(key), "is required");
    }
    const Json& value = json_.at(key);
    if (!value.is_array()) {
      throw ValidationError(fieldPath(key), "must be an array");
    }
    return value;
  }

  [[nodiscard]] std::string fieldPath(std::string_view key) const {
    return path_.empty() ? std::string(key) : path_ + "." + std::string(key);
  }

  template <typename T>
  static T convert(const Json& value, const std::string& path) {
    if constexpr (std::is_same_v<T, bool>) {
      if (!value.is_boolean()) throw ValidationError(path, "must be a boolean");
      return value.get<bool>();
    } else if constexpr (std::is_same_v<T, std::string>) {
      if (!value.is_string()) throw ValidationError(path, "must be a string");
      return value.get<std::string>();
    } else if constexpr (std::is_same_v<T, double>) {
      if (!value.is_number()) throw ValidationError(path, "must be a number");
      return value.get<double>();
    } else if constexpr (std::is_integral_v<T>) {
      if (!value.is_number_integer()) throw ValidationError(path, "must be an integer");
      if (value.is_number_unsigned()) {
        const auto v = value.get<std::uint64_t>();
        if (v > static_cast<std::uint64_t>(std::numeric_limits<T>::max())) {
          throw ValidationError(path, "is out of range");
        }
        return static_cast<T>(v);
      }
      const auto v = value.get<std::int64_t>();
      if constexpr (std::is_unsigned_v<T>) {
        if (v < 0) throw ValidationError(path, "must be non-negative");
      } else {
        if (v < std::numeric_limits<T>::min() || v > std::numeric_limits<T>::max()) {
          throw ValidationError(path, "is out of range");
        }
      }
      return static_cast<T>(v);
    } else {
      static_assert(sizeof(T) == 0, "Unsupported JSON field type");
    }
  }

 private:
  const Json& json_;
  std::string path_;
};

}  // namespace sp::api
