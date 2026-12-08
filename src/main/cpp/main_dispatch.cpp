#include "main_dispatch.h"
#include "main_live.h"

#include "main_arg_parsing.h"
#include "main_diagnostics.h"
#include "main_self_update.h"
#include "main_stdin.h"

#include <reqpack/types.h>

#include "cli/cli.h"
#include <reqpack/build_info.h>
#include <reqpack/orchestrator.h>
#include <reqpack/host_info.h>
#include <reqpack/plugin_test_runner.h>
#include <reqpack/remote_client.h>
#include <reqpack/remote_profiles.h>
#include <reqpack/serve_remote.h>
#include "output/command_output.h"
#include "output/idisplay.h"
#include "output/logger.h"
#include "output/package_info_format.h"
#include "output/query_result_json.h"

#include <exception>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

int run_security_status(const ReqPackConfig& config, Logger& logger);

namespace {

int run_host_refresh(Logger& logger) {
    const std::shared_ptr<const HostInfoSnapshot> snapshot = HostInfoService::refreshSnapshot();
    logger.logStdout("host refresh: cache updated");
    logger.logStdout("host os: " + snapshot->platform.osFamily);
    logger.logStdout("host arch: " + snapshot->platform.arch);
    logger.logStdout("host cache: " + default_reqpack_host_info_cache_path().string());
    return 0;
}

int count_installed_plugins(const ReqPackConfig& config) {
    int count = 1;
    std::error_code error;
    const std::filesystem::path pluginRoot(config.registry.pluginDirectory);
    if (!std::filesystem::exists(pluginRoot, error)) {
        return count;
    }
    for (const auto& entry : std::filesystem::directory_iterator(pluginRoot, error)) {
        if (!entry.is_directory()) {
            continue;
        }
        if (std::filesystem::exists(entry.path() / "run.lua")) {
            ++count;
        }
    }
    return count;
}

int run_info_command(const ReqPackConfig& config, Logger& logger) {
    PackageInfo info;
    info.system = "rqp";
    info.name = config.applicationName.empty() ? "ReqPack" : config.applicationName;
    info.version = reqpack_build_release_id();
    info.status = "builtin";
    info.summary = "ReqPack Native Package Manager";
    info.description = info.summary;
    info.extraFields.emplace_back("Plugins", std::to_string(count_installed_plugins(config)) + " installed");

    if (config.display.jsonOutput) {
        emit_local_rqp_info_json(config, reqpack_build_release_id());
        logger.flushSync();
        return 0;
    }
    CommandOutput output;
    output.mode = DisplayMode::INFO;
    output.sessionItems = {"rqp"};
    output.blocks.push_back(make_command_raw_text_block(format_package_info(info)));
    output.success = true;
    output.succeeded = 1;
    render_command_output(output);
    logger.flushSync();
    return 0;
}

}  // namespace

namespace {

void apply_request_security_policy(
    ReqPackConfig& config,
    const std::vector<Request>& requests,
    const ReqPackConfigOverrides& configOverrides
) {
    if (configOverrides.securityEnabled.has_value()) {
        return;
    }

    for (const Request& request : requests) {
        if (request.action == ActionType::AUDIT) {
            config.security.enabled = true;
            return;
        }
    }
}

}  // namespace

int dispatch_main_command(Cli& cli,
                          ReqPackConfig& config,
                          const std::filesystem::path& configPath,
                          const ReqPackConfigOverrides& configOverrides,
                          Logger& logger,
                          IDisplay* display,
                          const std::vector<std::string>& rawArguments,
                          int argc,
                          char* argv[]) {
    ServeRuntimeOptions serveOptions;
    std::string serveError;
    const bool isServeCommand = parse_serve_runtime_options(rawArguments, serveOptions, serveError);
    if (isServeCommand) {
        if (!serveError.empty()) {
            logger.diagnostic(make_error_diagnostic(
                "remote",
                "Serve command is invalid",
                "Remote or stdin serve options could not be parsed.",
                "Check serve flags and values, then run `rqp serve --help`.",
                serveError,
                "serve",
                "remote"
            ));
            logger.flushSync();
            return 1;
        }
        if (!serveOptions.readonlyExplicit) {
            serveOptions.readonly = config.remote.readonly;
        }
        if (!serveOptions.maxConnectionsExplicit) {
            serveOptions.maxConnections = config.remote.maxConnections;
        }
        if (serveOptions.useStdin) {
            return run_stdin_serve_loop(cli, config, serveOptions.inheritedArguments);
        }
        return run_remote_serve(cli, config, configPath, configOverrides, logger, display, serveOptions);
    }

    RemoteClientInvocation remoteInvocation;
    std::string remoteError;
    const bool isRemoteCommand = parse_remote_client_invocation(rawArguments, remoteInvocation, remoteError);
    if (isRemoteCommand) {
        if (!remoteError.empty()) {
            logger.diagnostic(make_error_diagnostic(
                "remote",
                "Remote command is invalid",
                "Remote client invocation could not be parsed.",
                "Check remote profile name and forwarded command syntax, then run `rqp remote --help`.",
                remoteError,
                "remote",
                "client"
            ));
            logger.flushSync();
            return 1;
        }

        try {
            return run_remote_client(config,
                                     default_remote_profiles_path(),
                                     remoteInvocation.profileName,
                                     remoteInvocation.forwardedArguments,
                                     display);
        } catch (const std::exception& e) {
            logger.diagnostic(make_error_diagnostic(
                "remote",
                "Remote command execution failed",
                "ReqPack could not complete request against configured remote profile.",
                "Verify remote profile settings, connectivity, and authentication.",
                e.what(),
                remoteInvocation.profileName,
                "client"
            ));
            logger.flushSync();
            return 1;
        }
    }

    if (is_action_stdin_command(rawArguments, "install")) {
        return run_stdin_action_batch(cli, config, inherited_stream_arguments(rawArguments), ActionType::INSTALL, "install");
    }

    if (is_action_stdin_command(rawArguments, "remove")) {
        return run_stdin_action_batch(cli, config, inherited_stream_arguments(rawArguments), ActionType::REMOVE, "remove");
    }

    if (is_action_stdin_command(rawArguments, "update")) {
        return run_stdin_action_batch(cli, config, inherited_stream_arguments(rawArguments), ActionType::UPDATE, "update");
    }

    if (is_self_update_command(rawArguments)) {
        const int result = run_self_update(config, logger);
        logger.flushSync();
        return result;
    }

    if (is_host_refresh_command(rawArguments)) {
        const int result = run_host_refresh(logger);
        logger.flushSync();
        return result;
    }

    if (is_security_status_command(rawArguments)) {
        const int result = run_security_status(config, logger);
        return result;
    }

    if (is_version_command(rawArguments)) {
        std::cout << config.applicationName << ' ' << reqpack_build_release_id() << '\n';
        logger.flushSync();
        return 0;
    }

    if (is_info_command(rawArguments)) {
        return run_info_command(config, logger);
    }

    if (is_live_command(rawArguments)) {
        const int result = run_live_command(config, logger, configPath, rawArguments);
        logger.flushSync();
        return result;
    }

    const PluginTestCliParseResult pluginTest = parse_plugin_test_invocation(rawArguments);
    if (pluginTest.matched) {
        if (pluginTest.helpRequested) {
            print_plugin_test_help(std::cout);
            logger.flushSync();
            return 0;
        }
        if (!pluginTest.error.empty()) {
            logger.diagnostic(plugin_test_diagnostic(
                "Plugin test invocation is invalid",
                "Required `test-plugin` arguments were missing or malformed.",
                "Run `rqp test-plugin --help` and retry with a plugin plus one or more case files.",
                pluginTest.error
            ));
            logger.flushSync();
            return 1;
        }

        try {
            const PluginTestRunReport report = run_plugin_test_cases(config, pluginTest.invocation);
            logger.flushSync();
            print_plugin_test_report(report, std::cout);
            logger.flushSync();
            return report.failed == 0 ? 0 : 1;
        } catch (const std::exception& error) {
            logger.diagnostic(plugin_test_diagnostic(
                "Plugin test execution failed",
                "ReqPack could not execute requested hermetic plugin test suite.",
                "Check plugin path, case files, and fake execution rules, then retry.",
                error.what()
            ));
            logger.flushSync();
            return 1;
        }
    }

    const std::vector<Request> requests = cli.parse(argc, argv, config);
    if (requests.empty()) {
        if (cli.parseFailed()) {
            std::string parseError = cli.lastParseError();
            if (parseError.empty()) {
                parseError = "command line could not be parsed";
            }
            std::string hint = "Run 'rqp --help' or 'rqp <command> -h'. Nothing was changed.";
            if (parseError.rfind("unknown flag ", 0) == 0 || parseError.rfind("missing value for flag ", 0) == 0) {
                std::string hintCommand = "rqp";
                for (std::size_t index = 0; index < rawArguments.size(); ++index) {
                    const std::string& argument = rawArguments[index];
                    if (argument == "--config" || argument == "-c" || argument == "--plugin-dir" ||
                        argument == "--registry" || argument == "--log-level" || argument == "--jobs" ||
                        argument == "-j") {
                        ++index;
                        continue;
                    }
                    if (!argument.empty() && argument.front() != '-') {
                        hintCommand = "rqp " + argument;
                        break;
                    }
                }
                hint = "Run '" + hintCommand + " -h'. Nothing was changed.";
            }
            emit_cli_failure(config.display.jsonOutput, parseError, hint);
            logger.flushSync();
            return cli_failure_exit_code(parseError);
        }
        cli.print_help();
        logger.flushSync();
        return 0;
    }

    apply_request_security_policy(config, requests, configOverrides);

    Orchestrator orchestrator(requests, config);
    const int result = orchestrator.run();
    logger.flushSync();
    return result;
}
