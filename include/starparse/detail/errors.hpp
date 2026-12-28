#pragma once

#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace StarParse {
    enum class ErrorKind {
        UNKNOWN_OPTION,
        MISSING_VALUE,
        INVALID_VALUE,
        MISSING_REQUIRED,
        DUPLICATE_VALUE,
        DUPLICATE_OPTION,
        EXCEPTION,
        OUT_OF_RANGE,
        INVALID_CHOICE,
        VALIDATION_FAILED,
        CUSTOM_PARSING_FAILED,
        READING_ENV_FAILED,
        INVALID_ENV_VALUE,
        MISSING_SUBCOMMAND,
        AMBIGUOUS_OPTION,
        MISSING_DEPENDENCY,  // Needs{}
        INVALID_OVERLAP,     // Excludes{}
        READING_RESPONSE_FAILED,
        INVALID_RESPONSE_FILE,
        INVALID_STRING_LENGTH,
    };

    struct ParseError {
        ErrorKind kind;
        std::string input_value{};
        std::string detail{};
        std::optional<std::string_view> current_argument{std::nullopt};
        size_t argv_index{};

        [[nodiscard]] std::string to_string() const {
            const std::string_view option = current_argument.value_or("");
            switch (kind) {
                case ErrorKind::UNKNOWN_OPTION:
                    return std::format("Unexpected argument '{}'{}", input_value, detail);
                case ErrorKind::MISSING_VALUE:
                    return std::format("Missing value for argument '{}'", option);
                case ErrorKind::INVALID_VALUE:
                    return std::format("Could not parse input '{}' for argument '{}'", input_value, option);
                case ErrorKind::MISSING_REQUIRED:
                    return std::format("Missing value for required option '{}'", option);
                case ErrorKind::DUPLICATE_VALUE:
                    return std::format("Duplicate value '{}' provided for option '{}'", input_value, option);
                case ErrorKind::DUPLICATE_OPTION:
                    return std::format("Duplicate option '{}' provided", option);
                case ErrorKind::EXCEPTION:
                    return std::format("Exception thrown while validating input '{}': {}", input_value, detail);
                case ErrorKind::OUT_OF_RANGE:
                    return std::format("Value {} is out of range for argument '{}'; {}", input_value, option, detail);
                case ErrorKind::INVALID_CHOICE:
                    return std::format("Invalid choice '{}' for argument '{}'; allowed choices are {}", input_value,
                                       option, detail);
                case ErrorKind::VALIDATION_FAILED:
                    return std::format("Validation failed for input '{}': {}", input_value, detail);
                case ErrorKind::CUSTOM_PARSING_FAILED:
                    return std::format("Annotated parser failed for input '{}': {}", input_value, detail);
                case ErrorKind::READING_ENV_FAILED:
                    return std::format("Failed to read from dotenv file '{}': {}", input_value, detail);
                case ErrorKind::INVALID_ENV_VALUE:
                    return std::format("Error at line {} while reading dotenv line '{}': {}", argv_index, input_value,
                                       detail);
                case ErrorKind::MISSING_SUBCOMMAND:
                    return "At least one subcommand must be specified";
                case ErrorKind::AMBIGUOUS_OPTION:
                    return std::format("Ambiguous option '{}'. Potential matches are {}", input_value, detail);
                case ErrorKind::MISSING_DEPENDENCY:
                    return std::format("Must specify a value for option: '{}'", detail);
                case ErrorKind::INVALID_OVERLAP:
                    return std::format("Option '{}' cannot be used in conjunction with: '{}'", option, detail);
                case ErrorKind::READING_RESPONSE_FAILED:
                    return std::format("Failed to read response file '{}': {}", input_value, detail);
                case ErrorKind::INVALID_RESPONSE_FILE:
                    return std::format("Invalid response file '{}': {}", input_value, detail);
                case ErrorKind::INVALID_STRING_LENGTH:
                    return std::format("Invalid string length for option '{}'; {}", option, detail);
                default:
                    return std::format("Unknown error: '{}'", input_value);
            }
        }
    };
}  // namespace StarParse

template<>
struct std::formatter<StarParse::ParseError> : std::formatter<std::string> {
    template<typename FormatContext>
    auto format(const StarParse::ParseError& e, FormatContext& ctx) const {
        return std::formatter<std::string>::format(e.to_string(), ctx);
    }
};
