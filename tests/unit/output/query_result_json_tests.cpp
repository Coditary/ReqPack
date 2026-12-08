#include <catch2/catch.hpp>

#include "output/query_result_json.h"
#include "output/run_result_json.h"

TEST_CASE("query result json groups list items by system", "[unit][output][json]") {
    std::vector<PackageInfo> items;
    items.push_back(PackageInfo {.system = "rqp", .name = "wuji-ai", .version = "1.0.0"});
    items.push_back(PackageInfo {.system = "npm", .name = "react", .version = "18.3.1"});

    const RunResultJsonDocument document = build_query_packages_document(ActionType::LIST, items);
    const std::string json = serialize_run_result_json(document);

    CHECK(json.find("\"ok\":true") != std::string::npos);
    CHECK(json.find("\"rqp\":[") != std::string::npos);
    CHECK(json.find("\"name\":\"wuji-ai\"") != std::string::npos);
    CHECK(json.find("\"status\":\"listed\"") != std::string::npos);
    CHECK(json.find("\"npm\":[") != std::string::npos);
}

TEST_CASE("query result json includes latestVersion for outdated items", "[unit][output][json]") {
    std::vector<PackageInfo> items;
    items.push_back(PackageInfo {.system = "dnf", .name = "curl", .version = "7.0", .latestVersion = "8.0", .installed = "7.0"});

    const std::string json = serialize_run_result_json(build_query_packages_document(ActionType::OUTDATED, items));
    CHECK(json.find("\"latestVersion\":\"8.0\"") != std::string::npos);
    CHECK(json.find("\"status\":\"outdated\"") != std::string::npos);
}

TEST_CASE("query result json includes artifact scope type and paths", "[unit][output][json]") {
    PackageInfo item {.system = "rqp", .name = "librqp", .version = "1.3.1", .status = "installed"};
    item.scope = "project";
    item.artifactType = "devel";
    item.hasPaths = true;
    item.paths.root = "/home/user/proj/.rqp/pkg/librqp-1.3.1";
    item.paths.lib = {"/home/user/proj/.rqp/pkg/librqp-1.3.1/lib"};
    item.paths.include = {"/home/user/proj/.rqp/pkg/librqp-1.3.1/include"};
    item.paths.pkgconfig = {"/home/user/proj/.rqp/pkg/librqp-1.3.1/lib/pkgconfig"};

    const std::string json = serialize_run_result_json(build_query_packages_document(ActionType::LIST, {item}));
    CHECK(json.find("\"status\":\"installed\"") != std::string::npos);
    CHECK(json.find("\"scope\":\"project\"") != std::string::npos);
    CHECK(json.find("\"type\":\"devel\"") != std::string::npos);
    CHECK(json.find("\"bin\":[]") != std::string::npos);
    CHECK(json.find("\"lib\":[\"/home/user/proj/.rqp/pkg/librqp-1.3.1/lib\"]") != std::string::npos);
    CHECK(json.find("\"include\":[\"/home/user/proj/.rqp/pkg/librqp-1.3.1/include\"]") != std::string::npos);
    CHECK(json.find("\"pkgconfig\":[\"/home/user/proj/.rqp/pkg/librqp-1.3.1/lib/pkgconfig\"]") != std::string::npos);
}
