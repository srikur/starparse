#pragma once

#include <algorithm>
#include <array>
#include <bitset>
#include <cctype>
#include <format>
#include <memory>
#include <meta>
#include <numeric>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include <starparse/detail/annotations.hpp>
#include <starparse/detail/assertions.hpp>
#include <starparse/detail/errors.hpp>
#include <starparse/detail/file.hpp>
#include <starparse/detail/settings.hpp>
#include <starparse/detail/terminal.hpp>
#include <starparse/detail/utilities.hpp>

namespace StarParse::detail::Parser {
    using namespace StarParse::detail::Utilities;
    using namespace StarParse::detail::Assertions;
    using DefaultValues = std::vector<std::optional<std::string>>;
    using StrDoubleVec = std::vector<std::vector<std::string>>;

    struct ArgAttributes {
        size_t argv_index{};
        bool dashed{};
        bool double_dashed{};
        bool is_help{};
        bool is_version{};
        bool is_positional{};
        bool is_separator{};
        bool is_subcommand{};
        bool has_value{};
        bool is_response_file{};
        std::string_view name{};
        std::string_view value{};

        ArgAttributes() = default;

        explicit ArgAttributes(std::string_view argument, const size_t index, const bool separator_seen,
                               const bool response_file_enabled)
            : argv_index(index) {
            if (!separator_seen && response_file_enabled && argument.starts_with('@') && !argument.starts_with("@@")) {
                is_response_file = true;
                name = argument.substr(1);
                return;
            }
            if (!separator_seen && response_file_enabled && argument.starts_with("@@")) {
                argument.remove_prefix(1);
            }

            if (separator_seen || !argument.starts_with('-')) {
                is_positional = true;
                name = argument;
                return;
            }
            if (argument.starts_with('-') && argument.size() == 1) {
                is_positional = true;
                name = argument;
                dashed = true;
                return;
            }

            if (argument.starts_with('-') && argument.size() > 1 && argument.at(1) != '-') {
                dashed = true;
                argument.remove_prefix(1);
                name = argument;
            } else if (argument.starts_with("--")) {
                if (argument.size() == 2) {
                    is_separator = true;
                } else {
                    double_dashed = true;
                    argument.remove_prefix(2);
                    name = argument;
                }
            }

            if (const auto equals = name.find('='); equals != std::string_view::npos) {
                value = name.substr(equals + 1);
                has_value = true;
                name = name.substr(0, equals);
            }
            if (double_dashed && name == "help") {
                is_help = true;
            } else if (double_dashed && name == "version") {
                is_version = true;
            }
        }
    };

    template<typename T>
    bool matches_full_name(std::string_view name, const Settings& settings) {
        static constexpr auto members =
            std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::current()));
        bool found{false};
        template for (constexpr auto m : members) {
            constexpr bool named = is_named_argument<T>(m);
            if (named && does_match_name<m>(name, settings)) {
                found = true;
            }
        }
        return found;
    }

    template<typename T>
    bool matches_subcommand_name(const std::string_view name, const Settings& settings) {
        static constexpr auto members =
            std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::current()));
        bool found{false};
        template for (constexpr auto m : members) {
            if constexpr (has_annotation<detail::Subcommand_>(m)) {
                if (does_match_name<m>(name, settings, false))
                    found = true;
            }
        }
        return found;
    }

    inline bool istarts_with(const std::string_view text, const std::string_view prefix) {
        return text.size() >= prefix.size() && iequals(text.substr(0, prefix.size()), prefix);
    }

    // the first long spelling of M (name, kebab name, alias, or negation) that begins with prefix
    template<std::meta::info M>
    std::optional<std::string_view> spelling_with_prefix(const std::string_view prefix, const Settings& settings,
                                                         const bool allow_short_aliases) {
        const auto has_prefix = [&](const std::string_view spelling) {
            return spelling.starts_with(prefix) ||
                   (settings.allow_case_insensitivity && istarts_with(spelling, prefix));
        };
        if (has_prefix(snake_name_v<M>))
            return snake_name_v<M>;
        if (settings.allow_kebab_casing && has_prefix(kebab_name_v<M>))
            return kebab_name_v<M>;
        if (settings.allow_aliases) {
            for (const auto& alias : alias_names<M>()) {
                if (const std::string_view spelling{alias};
                    (allow_short_aliases || spelling.size() > 1) && has_prefix(spelling))
                    return spelling;
            }
        }
        if constexpr (is_flag_type(std::meta::type_of(M))) {
            if (settings.autogenerate_negations) {
                if (has_prefix(snake_negated_name_v<M>))
                    return snake_negated_name_v<M>;
                if (settings.allow_kebab_casing && has_prefix(kebab_negated_name_v<M>))
                    return kebab_negated_name_v<M>;
            }
        }
        return std::nullopt;
    }

    template<typename T>
    std::vector<std::string_view> inferred_option_matches(const std::string_view prefix, const Settings& settings) {
        static constexpr auto members =
            std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::current()));
        std::vector<std::string_view> matches;
        template for (constexpr auto m : members) {
            if constexpr (is_named_argument<T>(m)) {
                if (const auto spelling = spelling_with_prefix<m>(prefix, settings, false))
                    matches.push_back(*spelling);
            }
        }
        for (const std::string_view builtin : {std::string_view{"help"}, std::string_view{"version"}}) {
            if (builtin.starts_with(prefix) || (settings.allow_case_insensitivity && istarts_with(builtin, prefix)))
                matches.push_back(builtin);
        }
        return matches;
    }

    template<typename T>
    std::optional<std::string_view> inferred_subcommand_name(const std::string_view prefix, const Settings& settings) {
        static constexpr auto members =
            std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::current()));
        std::optional<std::string_view> found;
        auto count{0uz};
        template for (constexpr auto m : members) {
            if constexpr (has_annotation<detail::Subcommand_>(m)) {
                if (const auto spelling = spelling_with_prefix<m>(prefix, settings, true)) {
                    found = *spelling;
                    ++count;
                }
            }
        }
        return count == 1 ? found : std::nullopt;
    }

    // rewrites a.name to the full option spelling when 'a' is an unambiguous abbreviation of exactly one long option
    template<typename T>
    void resolve_inferred_option(ArgAttributes& a, const Settings& settings) {
        if (!settings.infer_arguments || !a.double_dashed || a.is_help || a.is_version ||
            matches_full_name<T>(a.name, settings))
            return;
        if (const auto matches = inferred_option_matches<T>(a.name, settings); matches.size() == 1) {
            a.name = matches.front();
            a.is_help = a.name == "help";
            a.is_version = a.name == "version";
        }
    }

    // rewrites a.name to the full subcommand spelling when 'a' is an unambiguous abbreviation of exactly one subcommand
    template<typename T>
    void resolve_inferred_subcommand(ArgAttributes& a, const Settings& settings) {
        if (!settings.infer_subcommands || !a.is_positional || a.dashed || matches_subcommand_name<T>(a.name, settings))
            return;
        if (const auto inferred = inferred_subcommand_name<T>(a.name, settings))
            a.name = *inferred;
    }

    template<typename T>
    bool is_flag(const char c, const Settings& settings) {
        static constexpr auto members =
            std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::current()));
        template for (constexpr auto m : members) {
            using M = [:std::meta::type_of(m):];
            if constexpr (is_flag_type(^^M) && is_named_argument<T>(m)) {
                if (does_match_name<m>(std::string_view{&c, 1}, settings)) {
                    return true;
                }
            }
        }
        return false;
    }

    template<typename T>
    bool is_flag_bundle(const std::string_view name, const Settings& settings) {
        if (name.size() < 2) {
            return false;
        }
        for (auto i{0uz}; i < name.size(); ++i) {
            // as soon as first non-bool option found, assume rest of string is value
            if (Utilities::option_takes_value<T>(name.substr(i, 1), true, settings)) {
                return true;
            }
            if (!is_flag<T>(name[i], settings))
                return false;
        }
        return true;
    }

    struct ArgContext {
        bool separator_seen{};
    };

    template<typename T>
    std::string format_help(std::span<const size_t> command_path, const DefaultValues& defaults,
                            const std::string& command_name, std::string usage, const Settings& settings) {
        static constexpr auto members =
            std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::current()));
        constexpr auto program = extraction_of<Program>(^^T);
        constexpr auto prologue = extraction_of<Prologue>(^^T);
        constexpr auto epilogue = extraction_of<Epilogue>(^^T);

        struct ArgumentRow {
            size_t index{};
            std::string_view name;
            std::string description;
            bool required{};
        };

        struct HelpRow {
            std::string invocation;
            std::string description;
        };

        std::vector<ArgumentRow> arguments;
        std::vector<HelpRow> options;
        std::vector<HelpRow> commands;

        template for (constexpr auto m : members) {
            if constexpr (!is_hidden(m)) {
                using M = [:std::meta::type_of(m):];
                constexpr auto opt = extraction_of<Opt>(m);
                constexpr auto pos = extraction_of<Positional>(m);
                constexpr auto position = positional_index_of<T>(m);
                constexpr auto name = name_of(m);
                constexpr auto env = extraction_of<Env>(m);
                constexpr bool required = is_required(m);

                std::string description;
                if constexpr (opt.has_value()) {
                    if (opt->help_ != nullptr)
                        description = opt->help();
                }
                if constexpr (pos.has_value()) {
                    if (pos->help_ != nullptr)
                        description = pos->help();
                }
                if constexpr (env.has_value()) {
                    if (env->name != nullptr)
                        description += description.empty() ? std::format("[env: {}]", env->name)
                                                           : std::format(" [env: {}]", env->name);
                }
                if (const auto& default_value = defaults[member_index_of<T>(m)];
                    default_value && settings.print_help_default_values) {
                    description += description.empty() ? std::format("[default: {}]", *default_value)
                                                       : std::format(" [default: {}]", *default_value);
                }
                if constexpr (required) {
                    description += description.empty() ? "(required)" : " (required)";
                }

                if constexpr (has_annotation<detail::Subcommand_>(m)) {
                    using Child = [:value_type_of(^^M):];
                    constexpr auto child_program = extraction_of<Program>(^^Child);
                    if constexpr (child_program.has_value()) {
                        if (child_program->description != nullptr)
                            description = child_program->description;
                    }
                    std::string invocation{name};
                    if (settings.allow_aliases) {
                        for (const auto& alias : alias_names<m>()) {
                            invocation += std::format(", {}", alias);
                        }
                    }
                    commands.push_back({std::move(invocation), std::move(description)});
                } else {
                    if constexpr (position.has_value()) {
                        arguments.push_back({*position, name, description, required});
                    }
                    if constexpr (is_named_argument<T>(m)) {
                        std::string invocation{"    "};
                        if constexpr (opt.has_value()) {
                            if constexpr (opt->short_name != 0) {
                                invocation = std::format("-{}, ", opt->short_name);
                            }
                        }
                        invocation += std::format("--{}{}", settings.autogenerate_negations ? "[no]-" : "", name);
                        if constexpr (opt.has_value()) {
                            if constexpr (opt->metavar_ != nullptr && *opt->metavar_ != '\0') {
                                invocation += std::format(" {}", opt->metavar_);
                            }
                        }
                        if (settings.allow_aliases) {
                            for (const auto& alias : alias_names<m>()) {
                                const std::string_view a{alias};
                                invocation += std::format(", {}{}", a.size() == 1 ? "-" : "--", a);
                            }
                        }
                        if constexpr (!is_flag_type(^^M)) {
                            if constexpr (constexpr auto range_annotation = specialization_of<^^Range>(m)) {
                                using A = [:std::meta::remove_cv(std::meta::type_of(*range_annotation)):];
                                const auto range = std::meta::extract<A>(*range_annotation);
                                invocation += std::format(" <{}..{}>", range.min, range.max);
                            } else if constexpr (constexpr auto min_annotation = specialization_of<^^Min>(m)) {
                                using A = [:std::meta::remove_cv(std::meta::type_of(*min_annotation)):];
                                const auto mn = std::meta::extract<A>(*min_annotation);
                                invocation += std::format(" <{}..>", mn.value);
                            } else if constexpr (constexpr auto max_annotation = specialization_of<^^Max>(m)) {
                                using A = [:std::meta::remove_cv(std::meta::type_of(*max_annotation)):];
                                const auto mx = std::meta::extract<A>(*max_annotation);
                                invocation += std::format(" <..{}>", mx.value);
                            } else if constexpr (specialization_of<^^Choices>(m).has_value()) {
                                constexpr auto choices = get_annotation_list_values<m, ^^Choices>();
                                invocation += " <";
                                invocation.append_range(
                                    choices | std::views::transform([](const char* s) { return std::string_view{s}; }) |
                                    std::views::join_with('|'));
                                invocation += ">";
                            } else {
                                invocation += " <value>";
                            }
                        }
                        options.push_back({std::move(invocation), std::move(description)});
                    }
                }
            }
        }
        if (arguments.size() > 1)
            std::ranges::sort(arguments, {}, &ArgumentRow::index);
        std::string_view short_help = short_name_exists<T>("h") ? "" : "-h";
        std::string_view short_version = short_name_exists<T>("v") ? "" : "-v";
        options.push_back({std::format("{}, --help", short_help), "Show this help message"});
        options.push_back({std::format("{}, --version", short_version), "Show version information"});

        usage += " [options]";
        for (const auto& argument : arguments) {
            usage += argument.required ? std::format(" <{}>", argument.name) : std::format(" [{}]", argument.name);
        }

        if (!command_path.empty()) {
            template for (constexpr auto m : members) {
                if constexpr (has_annotation<detail::Subcommand_>(m)) {
                    if (command_path.front() == member_index_of<T>(m)) {
                        using Child = [:value_type_of(std::meta::type_of(m)):];
                        constexpr auto name = name_of(m);
                        return format_help<Child>(command_path.subspan(1), defaults,
                                                  std::format("{} {}", command_name, name),
                                                  std::format("{} {}", usage, name), settings);
                    }
                }
            }
        }
        if (!commands.empty())
            usage += " [command]";

        size_t column{0};
        for (const auto& argument : arguments)
            column = std::max(column, argument.name.size());
        for (const auto& option : options)
            column = std::max(column, option.invocation.size());
        for (const auto& command : commands)
            column = std::max(column, command.invocation.size());
        column += 2;

        const int width = Terminal::terminal_width();
        const auto row = [&](std::string_view name, std::string_view description) {
            if (description.empty())
                return std::format("  {}\n", name);
            return Terminal::wrap(std::format("  {:<{}}{}", name, column, description), width, column + 2) + '\n';
        };

        std::string text;
        if constexpr (program.has_value()) {
            if (program->description != nullptr && *program->description != '\0') {
                text += std::format("{} - {}\n\n", command_name, program->description);
            } else {
                text += std::format("{}\n\n", command_name);
            }
        }
        constexpr auto usage_override = extraction_of<Usage>(^^T);
        text += std::format("Usage: {}\n", usage_override ? usage_override->value : usage);
        if constexpr (prologue.has_value()) {
            if (prologue->value != nullptr && *prologue->value != '\0') {
                text += std::format("\n {}\n", prologue->value);
            }
        }
        if (!arguments.empty()) {
            text += "\nArguments:\n";
            for (const auto& argument : arguments) {
                text += row(argument.name, argument.description);
            }
        }
        text += "\nOptions:\n";
        for (const auto& option : options) {
            text += row(option.invocation, option.description);
        }
        if (!commands.empty()) {
            text += "\nCommands:\n";
            for (const auto& command : commands) {
                text += row(command.invocation, command.description);
            }
        }
        if constexpr (epilogue.has_value()) {
            if (epilogue->value != nullptr && *epilogue->value != '\0') {
                text += std::format("\n {}\n", epilogue->value);
            }
        }
        return text;
    }

    template<typename T, Settings S = Settings{}>
    class ParsedArgs {
       public:
        ParsedArgs(T out, DefaultValues defaults, const bool show_help, const bool show_version,
                   const std::string_view argv_name, std::vector<ParseError>& errors, std::vector<size_t> command_path,
                   StrDoubleVec response_args = {})
            : response_args_(std::move(response_args)),
              out_(std::move(out)),
              defaults_(std::move(defaults)),
              show_help_(show_help),
              show_version_(show_version),
              errors_(std::move(errors)),
              command_path_(std::move(command_path)),
              argv_name_(argv_name),
              settings_(S) {}

        ParsedArgs(const ParsedArgs&) = delete;

        ParsedArgs& operator=(const ParsedArgs&) = delete;

        ParsedArgs(ParsedArgs&&) = default;

        ParsedArgs& operator=(ParsedArgs&&) = default;

        T&& value() && {
            return std::move(out_);
        }

        explicit operator bool() const {
            return errors_.empty();
        }

        T& operator*() {
            return out_;
        }

        const T& operator*() const {
            return out_;
        }

        [[nodiscard]] auto operator->(this auto& self) noexcept {
            return std::addressof(self.out_);
        }

        [[nodiscard]] std::span<const ParseError> errors() const {
            return errors_;
        }

        [[nodiscard]] bool help_requested() const {
            return show_help_;
        }

        [[nodiscard]] bool version_requested() const {
            return show_version_;
        }

        // ReSharper disable once CppMemberFunctionMayBeStatic
        [[nodiscard]] std::string version() const {
            constexpr auto program = extraction_of<Program>(^^T);
            if constexpr (program.has_value()) {
                return Terminal::wrap(std::format("{} version {}", program->name, program->version));
            } else {
                return Terminal::wrap("No version information.");
            }
        }

        [[nodiscard]] std::string help() const {
            constexpr auto program = extraction_of<Program>(^^T);
            const std::string program_name = program.has_value() ? program->name : std::string{argv_name_};
            const std::string raw_help =
                format_help<T>(command_path_, defaults_, program_name, program_name, settings_);
            return Terminal::wrap(raw_help);
        }

        [[nodiscard]] std::string error_message() const {
            if (errors_.empty()) {
                return "";
            }
            const auto error_strings =
                errors_ | std::views::transform([](const ParseError& error) { return error.to_string(); }) |
                std::ranges::to<std::vector<std::string>>();
            return std::accumulate(error_strings.begin() + 1, error_strings.end(), error_strings[0],
                                   [](std::string a, const std::string& b) { return std::move(a) + '\n' + b; });
        }

       private:
        // Declared first so the text outlives parsed values and errors that reference it.
        StrDoubleVec response_args_;
        T out_{};
        DefaultValues defaults_{};
        bool show_help_{};
        bool show_version_{};
        std::vector<ParseError> errors_;
        std::vector<size_t> command_path_;
        std::string_view argv_name_;
        Settings settings_{};
    };

    template<typename T>
    bool is_bare_value(const std::string_view next, const Settings& settings) {
        if (next.size() > 1 && next.starts_with('-')) {
            // "--", "--foo", "-x" are options; "-5" and "-.5" are values unless a digit is itself a short name
            const bool numeric =
                std::isdigit(static_cast<unsigned char>(next[1])) ||
                (next[1] == '.' && next.size() > 2 && std::isdigit(static_cast<unsigned char>(next[2])));
            if (!numeric || short_name_exists<T>(next.substr(1, 1), settings.allow_case_insensitivity))
                return false;
        }
        if (matches_subcommand_name<T>(next, settings))
            return false;
        if (settings.infer_subcommands && inferred_subcommand_name<T>(next, settings))
            return false;
        return true;
    }

    template<typename T>
    bool takes_next_value(const ArgAttributes& option, const std::string_view next, const Settings& settings) {
        if (!Utilities::option_is_count<T>(option.name, option.dashed, settings))
            return true;
        return is_bare_value<T>(next, settings);
    }

    template<typename T>
    void get_arg_attrs_into(std::span<const std::string_view> args, const Settings& settings, size_t& i,
                            bool& separator_seen, std::vector<ArgAttributes>& attrs) {
        static constexpr auto members =
            std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::current()));
        for (; i < args.size(); ++i) {
            ArgAttributes a{args[i], i + 1, separator_seen, settings.allow_response_files};
            if (a.is_separator) {
                separator_seen = true;
                continue;
            }
            if (separator_seen) {
                // post-separator, all args are positional
                a.is_positional = true;
            } else if (a.dashed && !a.has_value && a.name.size() > 1 && !matches_full_name<T>(a.name, settings)) {
                if (is_flag_bundle<T>(a.name, settings)) {
                    for (auto f{0uz}; f < a.name.size(); ++f) {
                        ArgAttributes flag{a};
                        flag.name = a.name.substr(f, 1);
                        if (Utilities::option_takes_value<T>(flag.name, true, settings)) {
                            flag.value = a.name.substr(f + 1);
                            flag.has_value = !flag.value.empty();
                            if (!flag.has_value && i + 1 < args.size() &&
                                takes_next_value<T>(flag, args[i + 1], settings)) {
                                flag.value = args[++i];
                                flag.has_value = true;
                            }
                            attrs.push_back(flag);
                            break;
                        }
                        attrs.push_back(flag);
                    }
                    continue;
                }
            }
            resolve_inferred_option<T>(a, settings);
            if ((a.dashed || a.double_dashed) && !a.has_value &&
                Utilities::option_takes_value<T>(a.name, a.dashed, settings) && i + 1 < args.size() &&
                takes_next_value<T>(a, args[i + 1], settings)) {
                a.value = args[++i];
                a.has_value = true;
                const auto max = option_max_values<T>(a.name, a.dashed, settings);
                for (auto taken{1uz}; taken < max && i + 1 < args.size() && is_bare_value<T>(args[i + 1], settings);
                     ++taken) {
                    attrs.push_back(a);
                    a.value = args[++i];
                    a.argv_index = i + 1;
                }
            }
            if (a.dashed && a.name.size() == 1 && !short_name_exists<T>(a.name, settings.allow_case_insensitivity)) {
                if (a.name == "h" || (settings.allow_case_insensitivity && ascii_lower(a.name[0]) == 'h'))
                    a.is_help = true;
                else if (a.name == "v" || (settings.allow_case_insensitivity && ascii_lower(a.name[0]) == 'v'))
                    a.is_version = true;
            }

            // check for subcommand
            if (a.is_positional && !separator_seen) {
                resolve_inferred_subcommand<T>(a, settings);
                template for (constexpr auto m : members) {
                    if constexpr (has_annotation<detail::Subcommand_>(m)) {
                        using M = [:std::meta::type_of(m):];
                        static_assert(is_optional(^^M));
                        using Child = [:value_type_of(^^M):];

                        if (does_match_name<m>(a.name, settings, false)) {
                            a.is_subcommand = true;
                            a.is_positional = false;
                            attrs.push_back(a);
                            i++;
                            get_arg_attrs_into<Child>(args, settings, i, separator_seen, attrs);
                            return;
                        }
                    }
                }
            }
            attrs.push_back(a);
        }
    }

    template<typename T>
    std::vector<ArgAttributes> get_arg_attrs(const std::span<const std::string_view> args, const Settings& settings) {
        std::vector<ArgAttributes> attr_array;
        attr_array.reserve(args.size());
        bool separator_seen{false};
        auto index{0uz};
        get_arg_attrs_into<T>(args, settings, index, separator_seen, attr_array);
        return attr_array;
    }

    inline std::expected<std::vector<ArgAttributes>, ParseError> get_response_args(StrDoubleVec& response_storage,
                                                                                   const ArgAttributes& attr) {
        if (auto response_args = File::read_response_file(attr.name)) {
            response_storage.push_back(std::move(*response_args));
            const std::vector<std::string_view> response_views{response_storage.back().begin(),
                                                               response_storage.back().end()};
            return std::views::transform(
                       response_views,
                       [&](const std::string_view& response_line) {
                           ArgAttributes a{};
                           if (const auto equals = response_line.find('='); equals != std::string_view::npos) {
                               a.value = response_line.substr(equals + 1);
                               a.has_value = true;
                               a.name = response_line.substr(0, equals);
                               a.argv_index = attr.argv_index;
                               a.double_dashed = true;  // not sure if this is the best way to force regular behavior
                           }
                           return a;
                       }) |
                   std::ranges::to<std::vector<ArgAttributes>>();
        } else {
            response_args.error().argv_index = attr.argv_index;
            return std::unexpected(response_args.error());
        }
    }

    // TODO: Include args in error strings + consolidate?
    template<typename T, Settings S = Settings{}>
    void check_assertions() {
        // clang-format off
        static_assert(Assertions::check_annotation_placement<T>(), "misplaced annotation: Program belongs on the argument type; enum values only accept Alias");
        static_assert(Assertions::no_annotations_on_ignored_fields<T>(), "annotated fields need Opt, Positional, or Subcommand when another field uses Opt or Positional");
        static_assert(Assertions::no_duplicate_annotations<T>(), "annotations other than Alias may only appear once on an entity");
        static_assert(Assertions::check_name_values<T>(), "invalid option spelling: names and aliases must be nonempty, contain no whitespace or '=', and not start with '-'; short names cannot be whitespace, '-' or '='");
        static_assert(Assertions::check_positional_indices<T>(), "Positional indices must be unique, begin at 0, and increment contiguously");
        static_assert(Assertions::no_positional_containers<T>(), "a Positional container must be the final Positional index specified");
        static_assert(Assertions::no_required_optionals<T>(), "a Required field cannot have a std::optional type; drop one of the two");
        static_assert(Assertions::no_duplicate_short_names<T>(), "two fields cannot have duplicate Opt short names");
        static_assert(Assertions::no_duplicate_validators<T>(), "only one annotation among Min, Max, Range, Choices, or Validator can be applied to a single field");
        static_assert(Assertions::no_scalar_separators<T>(), "the Separator annotation cannot be applied to scalar fields");
        static_assert(Assertions::check_alias_collisions<T>(), "option names, short names, or aliases collide, or use reserved help/version names (including case and kebab spellings)");
        static_assert(Assertions::check_subcommand_collisions<T>(), "subcommand names or aliases collide (including case and kebab spellings)");
        static_assert(Assertions::check_enum_alias_collisions<T>(), "enum aliases or enumerator names collide (including case and kebab spellings)");
        static_assert(Assertions::check_subcommand_annotations<T>(), "Env cannot be used on a Subcommand-annotated field");
        static_assert(Assertions::check_requires_subcommand<T>(), "RequiresSubcommand belongs on the argument type, not a field");
        static_assert(Assertions::check_exclusion_groups<T>(), "Needs and Excludes values must either denote valid fields or group names");
        static_assert(Assertions::check_group_name_collisions<T>(), "Group names cannot collide with field names");
        static_assert(Assertions::check_negated_name_collisions<T>(S), "When negated names are enabled, fields cannot overlap with negated names");
        static_assert(Assertions::check_string_length_annotations<T>(), "Length, MinLength, and MaxLength can only be placed on string fields convertible to std::string_view");
        static_assert(Assertions::check_numeric_limit_bounds<T>(), "Min, Max, and Range must use values that fit within their type's bounds");
        // clang-format on
    }

    struct ParseState {
        bool help_requested{false};
        bool version_requested{false};
        std::vector<ParseError> errors{};
        std::vector<size_t> command_path{};
        std::unordered_map<std::string, std::string> env_vars{};
    };

    template<std::meta::info Mem, typename M>
    std::optional<std::string> format_default(M value) {
        if constexpr (is_optional(^^M)) {
            using E = [:value_type_of(^^M):];
            if (value) {
                const auto inner = format_default<Mem, E>(*value);
                return std::format("Optional[{}]", inner.value_or("empty"));
            }
            return "Optional[empty]";
        } else if constexpr (std::same_as<M, bool>) {
            return value ? "true" : "false";
        } else if constexpr (std::constructible_from<M, std::string_view>) {
            return std::string{value};
        } else if constexpr (is_char_v<M> || std::is_arithmetic_v<M>) {
            // TODO: char might print int value need to check
            return std::to_string(value);
        } else if constexpr (std::is_enum_v<M>) {
            return std::to_string(std::to_underlying(value));
        } else {
            return std::nullopt;
        }
    }

    template<typename T>
    DefaultValues capture_defaults(T initial) {
        static constexpr auto members =
            std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::current()));
        constexpr auto sz = members.size();
        DefaultValues defaults(sz);
        template for (constexpr auto m : members) {
            defaults[member_index_of<T>(m)] = format_default<m>(initial.[:m:]);
        }
        return defaults;
    }

    template<typename T, Settings settings>
    void parse_into(std::span<const ArgAttributes> attributes, T& out, ParseState& state) {
        static constexpr auto members =
            std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::current()));
        check_assertions<T, settings>();
        std::array<size_t, members.size()> fields_set{};
        size_t next_positional{0uz};
        bool subcommand_entered{false};
        constexpr auto final_positional = static_cast<size_t>(get_positional_range<T>().second - 1);
        // TODO: is it possible for `members` to have > SIZE_T_MAX fields?
        std::bitset<members.size()> filled_positionals;
        const auto fill_positional = [&](const size_t position) {
            filled_positionals.set(position);
            while (next_positional < filled_positionals.size() && filled_positionals[next_positional])
                ++next_positional;
        };
        auto& errors = state.errors;
        std::vector<std::string_view> candidates = viable_candidate_names<T>(settings);

        if constexpr (constexpr auto file = extraction_of<annotations::File>(^^T)) {
            if (const auto parse_result = File::read_env_file(std::string_view{file->filename})) {
                state.env_vars = std::move(*parse_result);
            } else {
                state.errors.emplace_back(parse_result.error());
            }
        }

        for (auto i{0uz}; i < attributes.size(); ++i) {
            const auto& attrs = attributes[i];
            bool matched{false}, entered_child{false};

            if (attrs.is_help) {
                state.help_requested = true;
                break;
            }
            if (attrs.is_version) {
                state.version_requested = true;
                break;
            }
            // TODO: refactor/cleanup
            template for (constexpr auto m : members) {
                using M = [:std::meta::dealias(std::meta::remove_cv(std::meta::type_of(m))):];
                constexpr auto idx = member_index_of<T>(m);
                constexpr auto pos = positional_index_of<T>(m);
                constexpr bool fillable = pos.has_value() && !(is_container(^^M) && *pos == final_positional);
                if constexpr (has_annotation<detail::Subcommand_>(m)) {
                    if (attrs.is_subcommand && !matched && does_match_name<m>(attrs.name, settings, false)) {
                        subcommand_entered = true;
                        using Child = [:value_type_of(^^M):];
                        auto& child = out.[:m:];
                        if (!child)
                            child.emplace();
                        matched = true;
                        ++fields_set[idx];

                        state.command_path.push_back(idx);
                        parse_into<Child, settings>(attributes.subspan(i + 1), *child, state);
                        entered_child = true;
                    }
                } else {
                    if (attrs.is_positional) {
                        if constexpr (pos.has_value()) {
                            if (!matched && next_positional == *pos) {
                                matched = true;
                                if constexpr (fillable)
                                    fill_positional(*pos);
                                assign_from_string<m>(out.[:m:], attrs.name, attrs.argv_index, fields_set[idx], errors,
                                                               settings);
                            }
                        }
                    } else if (attrs.dashed || attrs.double_dashed) {
                        constexpr auto opt = extraction_of<Opt>(m);
                        constexpr bool named = is_named_argument<T>(m);
                        const bool matching_string = named && does_match_name<m>(attrs.name, settings);
                        if (!matched && matching_string) {
                            matched = true;
                            // check duplicate option setting
                            switch (settings.duplicate_option_policy) {
                                case DuplicateOptionPolicy::LAST_WINS:
                                    break;  // continue processing as normal
                                case DuplicateOptionPolicy::FIRST_WINS:
                                    if (fields_set[idx])
                                        continue;  // skip this arg
                                    break;
                                case DuplicateOptionPolicy::REPORT_ERROR:
                                    if (fields_set[idx]) {
                                        errors.push_back({
                                            .kind = ErrorKind::DUPLICATE_OPTION,
                                            .current_argument = attrs.name,
                                        });
                                        continue;
                                    }
                                    break;
                            }
                            if constexpr (is_flag_type(^^M)) {
                                if (attrs.has_value) {
                                    assign_from_string<m>(out.[:m:], attrs.value, attrs.argv_index, fields_set[idx],
                                                                   errors, settings);
                                } else {
                                    out.[:m:] = matches_non_negated_name<m>(attrs.name, settings);
                                }
                                if constexpr (fillable)
                                    fill_positional(*pos);
                                fields_set[idx] = 1;
                            } else {
                                if (!attrs.has_value) {
                                    if constexpr (is_count_type(^^M)) {
                                        if (settings.allow_repeated_counts) {
                                            increment_count<m>(out.[:m:], attrs.name, attrs.argv_index, errors,
                                                                        settings);
                                            ++fields_set[idx];
                                            if constexpr (fillable)
                                                fill_positional(*pos);
                                            continue;
                                        }
                                    }
                                    errors.push_back({
                                        .kind = ErrorKind::MISSING_VALUE,
                                        .current_argument = attrs.name,
                                    });
                                    continue;
                                }
                                assign_from_string<m>(out.[:m:], attrs.value, attrs.argv_index, fields_set[idx], errors,
                                                               settings);
                                if constexpr (fillable)
                                    fill_positional(*pos);
                            }
                        }
                    }
                }
            }
            if (entered_child)
                break;
            if (!matched) {
                const auto name_or_value = attrs.has_value ? attrs.value : attrs.name;

                // an abbreviation that fits several options was left unresolved by get_arg_attrs_into
                if (attrs.double_dashed && settings.infer_arguments) {
                    if (const auto matches = inferred_option_matches<T>(attrs.name, settings); matches.size() > 1) {
                        std::string detail;
                        for (const auto spelling : matches)
                            detail += std::format("{}--{}", detail.empty() ? "" : ", ", spelling);
                        errors.push_back({
                            .kind = ErrorKind::AMBIGUOUS_OPTION,
                            .input_value = std::string{attrs.name},
                            .detail = std::move(detail),
                            .argv_index = attrs.argv_index,
                        });
                        continue;
                    }
                }

                // compute edit distance candidates
                const auto min_candidate = std::ranges::fold_left(
                    candidates, std::pair{std::numeric_limits<size_t>::max(), ""},
                    [&](const std::pair<size_t, std::string_view>& best, const std::string_view candidate) {
                        const auto distance = edit_distance(name_or_value, candidate, settings);
                        return distance < best.first ? std::pair{distance, candidate} : best;
                    });
                const auto max_allowed_distance = std::max<size_t>(1, (name_or_value.size() + 2) / 3);
                std::string_view suggestion =
                    min_candidate.first <= max_allowed_distance ? min_candidate.second : std::string_view{};
                errors.push_back({
                    .kind = ErrorKind::UNKNOWN_OPTION,
                    .input_value = std::string{name_or_value},
                    .detail = suggestion.empty() ? "" : std::format(". Did you mean '{}'?", suggestion),
                    .argv_index = attrs.argv_index,
                });
            }
        }

        if (state.help_requested || state.version_requested)
            return;

        template for (constexpr auto m : members) {
            const size_t index = member_index_of<T>(m);
            if constexpr (constexpr auto env = extraction_of<Env>(m)) {
                constexpr std::string_view name = env_name_v<m>;
                if (fields_set[index] != 0)
                    continue;
                if (const auto process_env_value = File::read_env(name)) {
                    assign_from_string<m>(out.[:m:], *process_env_value, 0, fields_set[index], errors, settings);
                } else if (state.env_vars.contains(name.data())) {
                    assign_from_string<m>(out.[:m:], state.env_vars[name.data()], 0, fields_set[index], errors,
                                                   settings);
                }
            }
        }

        if constexpr (has_annotation<detail::RequiresSubcommand_>(^^T)) {
            if (!subcommand_entered) {
                state.errors.push_back({.kind = ErrorKind::MISSING_SUBCOMMAND});
            }
        }

        template for (constexpr auto m : members) {
            const size_t index = member_index_of<T>(m);
            constexpr std::meta::info member_type = std::meta::remove_cv(std::meta::type_of(m));
            if constexpr (is_required(m)) {
                if (fields_set[index] == 0) {
                    constexpr auto field_name = name_of(m);
                    state.errors.push_back({
                        .kind = ErrorKind::MISSING_REQUIRED,
                        .current_argument = std::optional{field_name},
                    });
                }
            }
            if constexpr (is_array(member_type)) {
                if (fields_set[index] && fields_set[index] < std::meta::tuple_size(member_type)) {
                    constexpr auto field_name = name_of(m);
                    state.errors.push_back({
                        .kind = ErrorKind::MISSING_VALUE,
                        .current_argument = std::optional{field_name},
                    });
                }
            }
            if (fields_set[index]) {
                if constexpr (specialization_of<^^Needs>(m).has_value()) {
                    static constexpr auto needs = get_annotation_list_values<m, ^^Needs>();
                    // can either be a field or a group
                    template for (constexpr auto value : needs) {
                        constexpr auto needs_field = member_named<T>(value);
                        static constexpr auto needs_group = std::define_static_array(group_named<T>(value));
                        if constexpr (needs_field.has_value()) {
                            const size_t needs_index = member_index_of<T>(*needs_field);
                            if (!fields_set[needs_index]) {
                                state.errors.push_back({
                                    .kind = ErrorKind::MISSING_DEPENDENCY,
                                    .detail = value,
                                });
                            }
                        } else if constexpr (!needs_group.empty()) {
                            template for (constexpr auto group_member : needs_group) {
                                const size_t group_member_index = member_index_of<T>(group_member);
                                constexpr auto field_name = name_of(group_member);
                                if (!fields_set[group_member_index]) {
                                    state.errors.push_back({
                                        .kind = ErrorKind::MISSING_DEPENDENCY,
                                        .detail = std::string{field_name},
                                    });
                                }
                            }
                        }
                    }
                }
                if constexpr (specialization_of<^^Excludes>(m).has_value()) {
                    static constexpr auto excludes = get_annotation_list_values<m, ^^Excludes>();
                    constexpr auto field_name = name_of(m);
                    template for (constexpr auto value : excludes) {
                        constexpr auto excludes_member = member_named<T>(value);
                        static constexpr auto excludes_group = std::define_static_array(group_named<T>(value));
                        if constexpr (excludes_member.has_value()) {
                            const size_t excludes_index = member_index_of<T>(*excludes_member);
                            if (fields_set[excludes_index]) {
                                state.errors.push_back({
                                    .kind = ErrorKind::INVALID_OVERLAP,
                                    .detail = value,
                                    .current_argument = std::optional{field_name},
                                });
                            }
                        } else if constexpr (!excludes_group.empty()) {
                            template for (constexpr auto group_member : excludes_group) {
                                const size_t group_member_index = member_index_of<T>(group_member);
                                constexpr auto group_field_name = name_of(group_member);
                                if (fields_set[group_member_index]) {
                                    state.errors.push_back({
                                        .kind = ErrorKind::INVALID_OVERLAP,
                                        .detail = std::string{group_field_name},
                                        .current_argument = std::optional{field_name},
                                    });
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    template<typename T, Settings settings>
    ParsedArgs<T, settings> parse(const std::span<const std::string_view> args, const std::string_view program_name,
                                  T initial = {}) {
        auto defaults = capture_defaults<T>(initial);
        T out{std::move(initial)};
        ParseState state{};
        std::vector<std::vector<std::string>> response_storage;
        std::vector<ArgAttributes> attr_array = get_arg_attrs<T>(args, settings);
        std::vector<ArgAttributes> final_attr_array;
        for (const ArgAttributes& attr : attr_array) {
            if (attr.is_response_file && settings.allow_response_files) {
                std::expected<std::vector<ArgAttributes>, ParseError> response_args =
                    get_response_args(response_storage, attr);
                response_args ? final_attr_array.append_range(*response_args)
                              : state.errors.push_back(response_args.error());
            } else {
                final_attr_array.push_back(attr);
            }
        }
        if (state.errors.empty())
            parse_into<T, settings>(final_attr_array, out, state);
        return ParsedArgs<T, settings>{
            std::move(out), std::move(defaults), state.help_requested,          state.version_requested,
            program_name,   state.errors,        std::move(state.command_path), std::move(response_storage),
        };
    }
}  // namespace StarParse::detail::Parser
