#include "cli/workspace_plugin_directory.h"

namespace {

bool is_plugin_tree(const std::filesystem::path& path) {
    std::error_code error;
    return std::filesystem::is_directory(path, error);
}

}  // namespace

std::optional<std::filesystem::path>
resolve_workspace_plugin_directory(const std::filesystem::path& cwd) {
    const std::filesystem::path plugins = cwd / "plugins";
    if (is_plugin_tree(plugins)) {
        return plugins;
    }

    const std::filesystem::path letterBuckets = cwd / "reqpack-plugins";
    if (is_plugin_tree(letterBuckets)) {
        return letterBuckets;
    }

    const std::filesystem::path parent = cwd.parent_path();
    if (!parent.empty() && parent != cwd) {
        const std::filesystem::path sibling = parent / "reqpack-plugins";
        if (is_plugin_tree(sibling)) {
            return sibling;
        }
    }

    return std::nullopt;
}
