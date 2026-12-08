#pragma once

#include <filesystem>
#include <optional>

// Auto-detect a workspace plugin tree when rqp still uses the default plugin dir.
// Preference: ./plugins, then ./reqpack-plugins, then ../reqpack-plugins (CLI checkout).
[[nodiscard]] std::optional<std::filesystem::path>
resolve_workspace_plugin_directory(const std::filesystem::path& cwd);
