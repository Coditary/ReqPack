#include "output/run_result_json.h"

#include "output/logger.h"
#include "platform/common/artifact_context.h"
#include "platform/common/types.h"

#include <rqp/security/json_util.h>

#include <iostream>
#include <map>
#include <sstream>
#include <utility>

std::string run_result_status_for_action(ActionType action, bool success, bool dryRun) {
	if (!success) {
		return "failed";
	}
	if (dryRun) {
		return "planned";
	}
	switch (action) {
		case ActionType::REMOVE:
			return "removed";
		case ActionType::UPDATE:
			return "updated";
		case ActionType::ENSURE:
		case ActionType::INSTALL:
		default:
			return "installed";
	}
}

void apply_resolved_artifact_to_run_result_item(RunResultJsonItem& item, const ArtifactContext& context) {
	if (context.legacy) {
		return;
	}
	if (item.scope.empty()) {
		item.scope = context.scope;
	}
	if (item.type.empty() && !context.type.empty() && context.type != "any") {
		item.type = context.type;
	}
}

void merge_package_paths_into_run_result_item(RunResultJsonItem& item, const PackageInfo& package) {
	if (!package.hasPaths) {
		return;
	}
	item.paths = package.paths;
	item.hasPaths = true;
	if (item.scope.empty() && !package.scope.empty()) {
		item.scope = package.scope;
	}
	if (item.type.empty() && !package.artifactType.empty()) {
		item.type = package.artifactType;
	}
}

std::string run_result_status_skipped(ActionType action) {
	(void)action;
	return "skipped";
}

static void append_json_string_array(std::ostringstream& stream, const std::string& key, const std::vector<std::string>& values,
                              bool& firstField) {
	if (!firstField) {
		stream << ',';
	}
	firstField = false;
	stream << '"' << rqp_json_escape(key) << "\":[";
	for (std::size_t index = 0; index < values.size(); ++index) {
		if (index > 0) {
			stream << ',';
		}
		stream << '"' << rqp_json_escape(values[index]) << '"';
	}
	stream << ']';
}

static void append_artifact_paths_json(std::ostringstream& stream, const ArtifactPaths& paths) {
	stream << "\"paths\":{";
	bool firstField = true;
	auto append_string = [&](const std::string& key, const std::string& value) {
		if (!firstField) {
			stream << ',';
		}
		firstField = false;
		stream << '"' << rqp_json_escape(key) << "\":\"" << rqp_json_escape(value) << '"';
	};
	append_string("root", paths.root);
	append_json_string_array(stream, "bin", paths.bin, firstField);
	append_json_string_array(stream, "lib", paths.lib, firstField);
	append_json_string_array(stream, "include", paths.include, firstField);
	append_json_string_array(stream, "pkgconfig", paths.pkgconfig, firstField);
	stream << '}';
}

std::string serialize_run_result_json(const RunResultJsonDocument& document) {
	std::map<std::string, std::vector<const RunResultJsonItem*>> bySystem;
	for (const RunResultJsonItem& item : document.items) {
		bySystem[item.system].push_back(&item);
	}

	std::ostringstream stream;
	stream << "{";
	stream << "\"ok\":" << (document.ok ? "true" : "false");
	stream << ",\"dryRun\":" << (document.dryRun ? "true" : "false");

	for (const auto& [system, items] : bySystem) {
		stream << ",\"" << rqp_json_escape(system) << "\":[";
		for (std::size_t index = 0; index < items.size(); ++index) {
			const RunResultJsonItem& item = *items[index];
			if (index > 0) {
				stream << ",";
			}
			stream << "{";
			stream << "\"name\":\"" << rqp_json_escape(item.name) << "\"";
			stream << ",\"version\":\"" << rqp_json_escape(item.version) << "\"";
			if (!item.latestVersion.empty()) {
				stream << ",\"latestVersion\":\"" << rqp_json_escape(item.latestVersion) << "\"";
			}
			stream << ",\"status\":\"" << rqp_json_escape(item.status) << "\"";
			if (!item.scope.empty()) {
				stream << ",\"scope\":\"" << rqp_json_escape(item.scope) << "\"";
			}
			if (!item.type.empty()) {
				stream << ",\"type\":\"" << rqp_json_escape(item.type) << "\"";
			}
			if (item.hasPaths) {
				stream << ',';
				append_artifact_paths_json(stream, item.paths);
			}
			if (!item.errorMessage.empty()) {
				stream << ",\"errorMessage\":\"" << rqp_json_escape(item.errorMessage) << "\"";
			}
			stream << "}";
		}
		stream << "]";
	}

	stream << "}";
	return stream.str();
}

void emit_run_result_json(const RunResultJsonDocument& document) {
	Logger::instance().flushSync();
	std::cout << serialize_run_result_json(document) << '\n';
	std::cout.flush();
}
