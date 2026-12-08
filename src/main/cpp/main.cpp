#include "main_completion.h"
#include "main_dispatch.h"
#include "main_live.h"

#include "cli/cli.h"
#include "cli/workspace_plugin_directory.h"
#include "main_diagnostics.h"
#include <reqpack/config.h>
#include <reqpack/security_bridge.h>
#include <reqpack/plugin_test_runner.h>
#include "output/display_factory.h"
#include "output/logger.h"

#include <curl/curl.h>

#include <clocale>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

constexpr const char* DEFAULT_MAIN_REGISTRY_URL = "https://github.com/Coditary/rqp-registry.git";

void configure_logger_from_config(Logger& logger, const ReqPackConfig& config) {
    logger.setLevel(to_string(config.logging.level));
    logger.setPattern(config.logging.pattern);
    logger.setBacktrace(config.logging.enableBacktrace, config.logging.backtraceSize);
    logger.setConsoleOutput(config.logging.consoleOutput);
    logger.setEnabledCategories(config.logging.enabledCategories);
    logger.setCaptureDisplayEvents(config.logging.captureDisplayEvents);
    if (config.logging.fileOutput) {
        logger.setFileSink(config.logging.filePath);
    } else {
        logger.disableFileSink();
    }
    if (config.logging.structuredFileOutput) {
        logger.setStructuredFileSink(config.logging.structuredFilePath);
    } else {
        logger.disableStructuredFileSink();
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    (void)std::setlocale(LC_ALL, "");
    Logger::instance().markProcessStart();

    if (const std::optional<int> completionExit = try_handle_completion_cli(argc, argv)) {
        return completionExit.value();
    }

    std::vector<std::string> rawArguments;
    rawArguments.reserve(static_cast<std::size_t>(argc > 1 ? argc - 1 : 0));
    for (int i = 1; i < argc; ++i) {
        rawArguments.emplace_back(argv[i]);
    }

    const PluginTestCliParseResult earlyPluginTest = parse_plugin_test_invocation(rawArguments);
    if (earlyPluginTest.matched && earlyPluginTest.helpRequested) {
        print_plugin_test_help(std::cout);
        return 0;
    }

    if (is_live_command(rawArguments)) {
        for (const std::string& argument : rawArguments) {
            if (argument == "--help" || argument == "-h") {
                print_live_run_help(std::cout);
                return 0;
            }
        }
    }

    {
        Cli earlyCliCheck;
        if (earlyCliCheck.handleHelp(argc, argv)) {
            return 0;
        }
    }

    if (curl_global_init(CURL_GLOBAL_ALL) != CURLE_OK) {
        return 1;
    }

    Cli cli;
    const ReqPackConfigOverrides configOverrides = cli.parseConfigOverrides(argc, argv);
    const bool jsonOutput = configOverrides.jsonOutput.value_or(false);
    if (configOverrides.errorMessage.has_value()) {
        emit_cli_failure(jsonOutput, configOverrides.errorMessage.value(),
                         "Check the flag spelling and pass its required value. Nothing was changed.");
        curl_global_cleanup();
        return cli_failure_exit_code(configOverrides.errorMessage.value());
    }

    const std::filesystem::path configPath = configOverrides.configPath.value_or(default_reqpack_config_path());
    ReqPackConfig defaults = default_reqpack_config();
    defaults.registry.remoteUrl = DEFAULT_MAIN_REGISTRY_URL;
    ReqPackConfig fileConfig;
    try {
        fileConfig = load_config_from_lua(configPath, defaults);
    } catch (const ConfigLoadError& error) {
        emit_cli_failure(jsonOutput, error.what(),
                         "Fix the reported file and line. ReqPack refused to continue with defaults or another config.");
        curl_global_cleanup();
        return 1;
    }
    ReqPackConfig config = apply_config_overrides(fileConfig, configOverrides);

    if (!configOverrides.pluginDirectory.has_value() &&
        !configOverrides.configPath.has_value() &&
        config.registry.pluginDirectory == defaults.registry.pluginDirectory) {
        if (const auto workspacePluginDirectory =
                resolve_workspace_plugin_directory(std::filesystem::current_path())) {
            config.registry.pluginDirectory = workspacePluginDirectory->string();
        }
    }

    Logger& logger = Logger::instance();
    configure_logger_from_config(logger, config);
    if (config.logging.consoleOutput && !configOverrides.logLevel.has_value() &&
        config.logging.level != LogLevel::TRACE && config.logging.level != LogLevel::DEBUG) {
        logger.setLevel("debug");
    }
    wire_reqpack_security_runtime();
    if (config.display.jsonOutput) {
        logger.setJsonOutputMode(true);
        logger.setConsoleOutput(false);
    }

    std::unique_ptr<IDisplay> display;
    if (!config.display.jsonOutput) {
        display = create_display(config.display);
        logger.setDisplay(display.get());
    }

    if (config.logging.consoleOutput && !config.display.jsonOutput) {
        logger.info("config: " + configPath.string());
        logger.info("plugins: " + config.registry.pluginDirectory);
        if (!config.registry.remoteUrl.empty()) {
            logger.info("registry: " + config.registry.remoteUrl);
        }
    }

    const int result = dispatch_main_command(
        cli,
        config,
        configPath,
        configOverrides,
        logger,
        display.get(),
        rawArguments,
        argc,
        argv
    );

    curl_global_cleanup();
    return result;
}
