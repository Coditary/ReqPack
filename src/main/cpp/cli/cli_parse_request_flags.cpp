#include "cli_parse_request_flags.h"

#include "platform/common/artifact_context.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <vector>

namespace cli_internal {

namespace {

std::optional<int> parse_int_flag_value(const std::string& raw) {
    try {
        std::size_t consumed = 0;
        const int value = std::stoi(raw, &consumed);
        if (consumed != raw.size()) {
            return std::nullopt;
        }
        return value;
    } catch (...) {
        return std::nullopt;
    }
}

bool assign_string_pack_flag(RqPackMetadataOverrides& overrides,
                             std::optional<std::string> RqPackMetadataOverrides::*field,
                             const std::string& value) {
    if (value.empty()) {
        return false;
    }
    overrides.*field = value;
    return true;
}

} // namespace

bool is_request_output_path_flag(const std::string& argument) {
    return argument == "--output" || argument == "-o";
}

bool is_request_force_flag(const std::string& argument) {
    return argument == "--force" || argument == "-f";
}

bool is_request_all_packages_flag(const std::string& argument) {
    return argument == "--all" || argument == "-a";
}

bool is_request_dry_run_flag(const std::string& argument) {
    return argument == "--dry-run" || argument == "-n";
}

bool is_request_plugins_flag(const std::string& argument) {
    return argument == "--plugins";
}

bool action_supports_table_layout_flags(ActionType action) {
    return action == ActionType::SEARCH || action == ActionType::LIST || action == ActionType::OUTDATED ||
           action == ActionType::AUDIT || action == ActionType::SBOM;
}

bool action_supports_force_flag(ActionType action) {
    return action == ActionType::AUDIT || action == ActionType::SBOM || action == ActionType::SNAPSHOT ||
           action == ActionType::PACK;
}

bool action_supports_output_path_flag(ActionType action) {
    return action == ActionType::AUDIT || action == ActionType::SBOM || action == ActionType::SNAPSHOT ||
           action == ActionType::PACK;
}

std::optional<std::string> canonical_request_flag_token(ActionType action, const std::string& argument) {
    if (argument == "--json") {
        return std::nullopt;
    }
    if ((action == ActionType::UPDATE || action == ActionType::LIST || action == ActionType::OUTDATED) &&
        is_request_all_packages_flag(argument)) {
        return std::string {"all"};
    }
    if (action == ActionType::UPDATE && is_request_plugins_flag(argument)) {
        return std::string {"plugins"};
    }
    if (action_supports_force_flag(action) && is_request_force_flag(argument)) {
        return std::string {"force"};
    }
    if (is_request_dry_run_flag(argument)) {
        return std::string {"dry-run"};
    }
    if (action_supports_table_layout_flags(action) && argument == "--wide") {
        return std::string {"wide"};
    }
    if (action_supports_table_layout_flags(action) && argument == "--no-wrap") {
        return std::string {"no-wrap"};
    }
    if (action == ActionType::LIST && argument == "--group") {
        return std::string {"group"};
    }
    return std::nullopt;
}

bool consume_pack_metadata_flag(const std::vector<std::string>& arguments,
                                std::size_t& index,
                                RqPackMetadataOverrides& overrides) {
    const std::string& argument = arguments[index];
    auto require_value = [&](std::optional<std::string> RqPackMetadataOverrides::*field) -> bool {
        if (index + 1 >= arguments.size()) {
            return false;
        }
        return assign_string_pack_flag(overrides, field, arguments[++index]);
    };

    if (argument == "--pack-version") {
        return require_value(&RqPackMetadataOverrides::version);
    }
    if (argument == "--pack-vendor") {
        return require_value(&RqPackMetadataOverrides::vendor);
    }
    if (argument == "--pack-maintainer-email") {
        return require_value(&RqPackMetadataOverrides::maintainerEmail);
    }
    if (argument == "--pack-url") {
        return require_value(&RqPackMetadataOverrides::url);
    }
    if (argument == "--pack-homepage") {
        return require_value(&RqPackMetadataOverrides::homepage);
    }
    if (argument == "--pack-source-url") {
        return require_value(&RqPackMetadataOverrides::sourceUrl);
    }
    if (argument == "--pack-architecture" || argument == "--pack-arch") {
        return require_value(&RqPackMetadataOverrides::architecture);
    }
    if (argument == "--pack-system") {
        if (index + 1 >= arguments.size()) {
            return false;
        }
        const std::string& value = arguments[++index];
        if (value.empty()) {
            return false;
        }
        overrides.systems.push_back(value);
        return true;
    }
    if (argument == "--pack-release" || argument == "--pack-revision") {
        if (index + 1 >= arguments.size()) {
            return false;
        }
        const std::optional<int> parsed = parse_int_flag_value(arguments[++index]);
        if (!parsed.has_value()) {
            return false;
        }
        if (argument == "--pack-release") {
            overrides.release = parsed;
        } else {
            overrides.revision = parsed;
        }
        return true;
    }

    return false;
}

namespace {

bool action_supports_artifact_flags(ActionType action) {
    return action == ActionType::INSTALL || action == ActionType::REMOVE || action == ActionType::UPDATE ||
           action == ActionType::LIST || action == ActionType::OUTDATED;
}

bool looks_like_flag(const std::string& argument) {
    if (argument.rfind("--", 0) == 0 && argument.size() > 2) {
        return true;
    }
    return argument.size() == 2 && argument[0] == '-' && std::isalpha(static_cast<unsigned char>(argument[1])) != 0;
}

std::string to_lower_copy(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return value;
}

std::optional<std::string> inline_flag_value(const std::string& argument, const std::string& name) {
    const std::string prefix = name + "=";
    if (argument.rfind(prefix, 0) != 0) {
        return std::nullopt;
    }
    return argument.substr(prefix.size());
}

ArtifactFlagConsumeResult failed(std::string error) {
    ArtifactFlagConsumeResult result;
    result.status = ArtifactFlagConsume::Failed;
    result.error = std::move(error);
    return result;
}

ArtifactFlagConsumeResult consumed() {
    ArtifactFlagConsumeResult result;
    result.status = ArtifactFlagConsume::Consumed;
    return result;
}

ArtifactFlagConsumeResult not_mine() {
    return {};
}

bool assign_scope(ArtifactSelection& selection, const std::string& scope, std::string& error) {
    if (!is_install_scope(scope)) {
        error = "invalid value for flag '--scope': " + scope;
        return false;
    }
    if (selection.scopeExplicit && selection.scope != scope) {
        error = "invalid value: conflicting scope flags";
        return false;
    }
    selection.scope = scope;
    selection.scopeExplicit = true;
    return true;
}

bool take_flag_value(const std::vector<std::string>& arguments, std::size_t& index, const std::string& argument,
                     const std::string& name, std::string& value, std::string& error) {
    if (const std::optional<std::string> inlineValue = inline_flag_value(argument, name); inlineValue.has_value()) {
        if (inlineValue->empty()) {
            error = "missing value for flag '" + name + "'";
            return false;
        }
        value = inlineValue.value();
        return true;
    }
    if (argument != name) {
        return false;
    }
    if (index + 1 >= arguments.size() || arguments[index + 1].empty() || looks_like_flag(arguments[index + 1])) {
        error = "missing value for flag '" + name + "'";
        return false;
    }
    value = arguments[++index];
    return true;
}

}  // namespace

ArtifactFlagConsumeResult consume_artifact_request_flag(ActionType action, const std::vector<std::string>& arguments,
                                                        std::size_t& index, ArtifactSelection& selection) {
    if (!action_supports_artifact_flags(action) || index >= arguments.size()) {
        return not_mine();
    }

    const std::string& argument = arguments[index];
    std::string error;

    auto require_scope = [&](const std::string& scope) -> ArtifactFlagConsumeResult {
        if (!assign_scope(selection, scope, error)) {
            return failed(std::move(error));
        }
        return consumed();
    };

    if (argument == "-S") {
        return require_scope("system");
    }
    if (argument == "-g" || argument == "--global") {
        return require_scope("user");
    }
    if (argument == "-p" || argument == "--project") {
        return require_scope("project");
    }
    if (argument == "--cache") {
        return require_scope("cache");
    }
    if (argument == "--scope" || argument.rfind("--scope=", 0) == 0) {
        std::string value;
        if (!take_flag_value(arguments, index, argument, "--scope", value, error)) {
            return argument == "--scope" || argument.rfind("--scope=", 0) == 0 ? failed(std::move(error)) : not_mine();
        }
        return require_scope(to_lower_copy(value));
    }
    if (argument == "-e" || argument == "--env" || argument.rfind("--env=", 0) == 0) {
        std::string value;
        if (!take_flag_value(arguments, index, argument, argument.rfind("--env=", 0) == 0 ? "--env" : argument, value,
                             error)) {
            if (argument == "-e") {
                return failed(error.empty() ? "missing value for flag '-e'" : error);
            }
            return failed(error.empty() ? "missing value for flag '--env'" : error);
        }
        if (!assign_scope(selection, "env", error)) {
            return failed(std::move(error));
        }
        if (selection.envName.has_value() && selection.envName.value() != value) {
            return failed("invalid value: conflicting env names");
        }
        selection.envName = value;
        return consumed();
    }
    if (argument == "-C" || argument == "--dir" || argument.rfind("--dir=", 0) == 0) {
        std::string value;
        const std::string name = argument == "-C" ? "-C" : "--dir";
        if (!take_flag_value(arguments, index, argument, name, value, error)) {
            return failed(error.empty() ? "missing value for flag '" + name + "'" : error);
        }
        selection.dir = value;
        return consumed();
    }
    if (argument == "--group" || argument.rfind("--group=", 0) == 0) {
        if (argument == "--group") {
            if (index + 1 >= arguments.size() || looks_like_flag(arguments[index + 1]) ||
                !is_dependency_group(arguments[index + 1])) {
                return not_mine();
            }
        }
        std::string value;
        if (!take_flag_value(arguments, index, argument, "--group", value, error)) {
            return failed(error.empty() ? "missing value for flag '--group'" : error);
        }
        value = to_lower_copy(value);
        if (!is_dependency_group(value)) {
            return failed("invalid value for flag '--group': " + value);
        }
        if (selection.groupExplicit && selection.group != value) {
            return failed("invalid value: conflicting dependency groups");
        }
        selection.group = value;
        selection.groupExplicit = true;
        return consumed();
    }

    const bool shortType = argument == "-t";
    const bool longType = argument == "--type" || argument.rfind("--type=", 0) == 0;
    if (!shortType && !longType) {
        return not_mine();
    }

    if (argument == "--type" &&
        (index + 1 >= arguments.size() || arguments[index + 1].empty() || looks_like_flag(arguments[index + 1]))) {
        return not_mine();
    }

    std::string value;
    const std::string name = shortType ? "-t" : "--type";
    if (!take_flag_value(arguments, index, argument, name, value, error)) {
        return failed(error.empty() ? "missing value for flag '" + name + "'" : error);
    }
    const ParsedArtifactType parsed = parse_artifact_type(value);
    if (!parsed.ok) {
        if (argument == "--type" && (action == ActionType::LIST || action == ActionType::OUTDATED)) {
            --index;
            return not_mine();
        }
        return failed(parsed.error);
    }
    if (selection.typeExplicit && selection.type != parsed.full) {
        return failed("invalid value: conflicting type flags");
    }
    selection.type = parsed.full;
    selection.typeExplicit = true;
    return consumed();
}

}  // namespace cli_internal
