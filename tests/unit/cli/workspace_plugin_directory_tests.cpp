#include <catch2/catch.hpp>

#include "cli/workspace_plugin_directory.h"

#include <filesystem>

namespace {

std::filesystem::path make_temp_tree(const std::string& name) {
    const auto root = std::filesystem::temp_directory_path() / ("reqpack-plugin-dir-" + name);
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    return root;
}

void touch_dir(const std::filesystem::path& path) {
    std::filesystem::create_directories(path);
}

}  // namespace

TEST_CASE("workspace plugin dir prefers ./plugins", "[unit][cli][plugins]") {
    const auto cwd = make_temp_tree("plugins-first");
    touch_dir(cwd / "plugins");
    touch_dir(cwd / "reqpack-plugins");
    const auto resolved = resolve_workspace_plugin_directory(cwd);
    REQUIRE(resolved.has_value());
    CHECK(*resolved == cwd / "plugins");
    std::filesystem::remove_all(cwd);
}

TEST_CASE("workspace plugin dir uses ./reqpack-plugins when plugins is absent", "[unit][cli][plugins]") {
    const auto cwd = make_temp_tree("letter-bucket");
    touch_dir(cwd / "reqpack-plugins" / "d" / "dnf");
    const auto resolved = resolve_workspace_plugin_directory(cwd);
    REQUIRE(resolved.has_value());
    CHECK(*resolved == cwd / "reqpack-plugins");
    std::filesystem::remove_all(cwd);
}

TEST_CASE("workspace plugin dir uses sibling reqpack-plugins from CLI checkout", "[unit][cli][plugins]") {
    const auto workspace = make_temp_tree("sibling");
    touch_dir(workspace / "reqpack-plugins" / "a" / "apt");
    const auto cliCwd = workspace / "reqpack";
    touch_dir(cliCwd);
    const auto resolved = resolve_workspace_plugin_directory(cliCwd);
    REQUIRE(resolved.has_value());
    CHECK(*resolved == workspace / "reqpack-plugins");
    std::filesystem::remove_all(workspace);
}

TEST_CASE("workspace plugin dir is empty without local plugin trees", "[unit][cli][plugins]") {
    const auto cwd = make_temp_tree("empty");
    CHECK_FALSE(resolve_workspace_plugin_directory(cwd).has_value());
    std::filesystem::remove_all(cwd);
}
