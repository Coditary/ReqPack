#pragma once

#include "output/diagnostic.h"
#include "output/idisplay.h"

#include <cstdio>
#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <memory>
#include <thread>
#include <cstdint>
#include <optional>
#include <vector>
#include <fstream>

// ─────────────────────────────────────────────────────────────────────────────
// OutputAction — identifies how a queued event should be processed.
//
// Display-prefixed actions drive IDisplay; Plugin-prefixed actions originate
// from plugin runtime callbacks.
// ─────────────────────────────────────────────────────────────────────────────
enum class OutputAction {
	// ── Logging / raw stdout ─────────────────────────────────────────────────
	LOG,               ///< Route through spdlog.
	DIAGNOSTIC,        ///< Route structured diagnostic through spdlog and JSONL.
	STDOUT,            ///< Write raw message to stdout.

	// ── Plugin runtime callbacks ─────────────────────────────────────────────
	PLUGIN_STATUS,     ///< emitStatus()   → IDisplay::onItemProgress (status)
	PLUGIN_PROGRESS,   ///< emitProgress() → IDisplay::onItemProgress
	PLUGIN_EVENT,      ///< emitEvent()    → IDisplay::onMessage
	PLUGIN_ARTIFACT,   ///< registerArtifact() → IDisplay::onMessage

	// ── Display session lifecycle ─────────────────────────────────────────────
	/// Signals start of a command.
	/// context: displayMode = (int)DisplayMode, payload = pipe-delimited ids.
	DISPLAY_SESSION_BEGIN,

	/// Signals end of a command.
	/// context: statusCode = 0 ok / 1 fail,
	///          payload    = "<succeeded>:<failed>"
	DISPLAY_SESSION_END,

	// ── Display item lifecycle ────────────────────────────────────────────────
	/// context: source = itemId, message = display label.
	DISPLAY_ITEM_BEGIN,

	/// context: source = itemId, progress fields carry current metrics.
	DISPLAY_ITEM_PROGRESS,

	/// context: source = itemId, message = step label.
	DISPLAY_ITEM_STEP,

	/// context: source = itemId.
	DISPLAY_ITEM_SUCCESS,

	/// context: source = itemId, message = skip reason.
	DISPLAY_ITEM_SKIPPED,

	/// context: source = itemId, message = failure reason.
	DISPLAY_ITEM_FAILURE,

	/// context: message = plain display line, source = optional source label.
	DISPLAY_MESSAGE,

	/// context: message = full-width text without default indent.
	DISPLAY_UNINDENTED_TEXT,

	// ── Display table output ─────────────────────────────────────────────────
	/// context: payload = pipe-delimited column headers.
	DISPLAY_TABLE_HEADER,

	/// context: payload = pipe-delimited cell values.
	DISPLAY_TABLE_ROW,

	DISPLAY_TABLE_END,

	// ── Control ──────────────────────────────────────────────────────────────
	FLUSH,
	STOP
};

// ─────────────────────────────────────────────────────────────────────────────
// OutputContext — payload attached to every queued OutputEvent.
// ─────────────────────────────────────────────────────────────────────────────
struct OutputContext {
	spdlog::level::level_enum level{spdlog::level::info};
	std::string               message{};
	std::string               category{};
	std::string               cause{};
	std::string               recommendation{};
	std::string               details{};
	std::string               source{};     ///< Plugin id / item id.
	std::string               scope{};      ///< Package name / sub-scope.
	int                       statusCode{0};
	std::optional<int>        progressPercent{};
	std::optional<std::uint64_t> currentBytes{};
	std::optional<std::uint64_t> totalBytes{};
	std::optional<std::uint64_t> bytesPerSecond{};
	std::string               eventName{};
	std::string               payload{};    ///< Multi-purpose encoded data.
	DiagnosticFields          contextFields{};
	bool                      mirrorToDisplay{true};
	int                       displayMode{0}; ///< Cast of DisplayMode enum.
};

struct OutputEvent {
	std::uint64_t id{0};
	OutputAction  action{OutputAction::LOG};
	OutputContext context{};
};

// ─────────────────────────────────────────────────────────────────────────────
// Logger — async single-consumer event queue + display routing.
//
// Usage:
//   Logger::instance().setDisplay(std::make_unique<PlainDisplay>());
//   Logger::instance().displaySessionBegin(DisplayMode::INSTALL, {"curl","wget"});
//   Logger::instance().emit(OutputAction::PLUGIN_PROGRESS, {...});
//   Logger::instance().displaySessionEnd(true, 2, 0);
// ─────────────────────────────────────────────────────────────────────────────
class Logger {
	std::shared_ptr<spdlog::logger> logger;
	std::vector<spdlog::sink_ptr>   sinks;
	/// Reference to the console sink so its level can be muted when a display renderer is active.
	std::shared_ptr<spdlog::sinks::sink> consoleSink;
	std::shared_ptr<spdlog::sinks::basic_file_sink_mt> textFileSink;
	std::thread                     worker;
	std::deque<OutputEvent>         queue;
	std::mutex                      queueMutex;
	std::condition_variable         queueCondition;
	std::mutex                      processedMutex;
	std::condition_variable         processedCondition;
	mutable std::mutex              settingsMutex;
	std::uint64_t                   nextEventId{0};
	std::uint64_t                   processedEventId{0};
	bool                            stopRequested{false};
	std::string                     pattern{"%^[%T] [%l] %v%$"};
	std::atomic<bool>              consoleOutputEnabled{true};
	std::atomic<bool>              jsonOutputMode{false};
	std::ofstream                   structuredFileStream;
	std::string                     structuredFilePath{};
	bool                            captureDisplayEvents{true};
	std::vector<std::string>        enabledCategories{};

	/// IDisplay implementation; accessed only on the worker thread after set.
	std::atomic<IDisplay*>          display{nullptr};
	std::atomic<int>                activeDisplayMode_{static_cast<int>(DisplayMode::IDLE)};
	std::chrono::steady_clock::time_point processStartedAt_{std::chrono::steady_clock::now()};

	Logger(const Logger&)            = delete;
	Logger& operator=(const Logger&) = delete;

	void        startWorker();
	void        enqueue(OutputEvent event);
	void        processLoop();
	void        processEvent(const OutputEvent& event);
	static std::string formatMessage(const OutputContext& context);
	void        updateConsoleSinkLevel();
	void        refreshSinks();
	bool        isCategoryEnabled(const OutputEvent& event) const;
	bool        shouldCaptureDisplayEvents() const;
	void        writeStructuredEvent(const OutputEvent& event);

	/// Route an OutputEvent to the active IDisplay (called on worker thread).
	void routeToDisplay(const OutputEvent& event);

public:
	Logger();
	~Logger();

	static Logger& instance();

	// ── Configuration ─────────────────────────────────────────────────────────

	void setLevel(const std::string& level);
	void setLevel(spdlog::level::level_enum level);
	void setPattern(const std::string& pattern);
	void setConsoleOutput(bool enable);
	bool isConsoleOutputEnabled() const;
	void markProcessStart();
	double processElapsedSeconds() const;
	DisplayMode activeDisplayMode() const;
	/// Hide plugin transcript/progress chrome during install/remove/update unless --verbose.
	bool quietTransactionTranscript() const;
	void setJsonOutputMode(bool enable);
	bool isJsonOutputMode() const;
	void setFileSink(const std::string& filename);
	void disableFileSink();
	void setStructuredFileSink(const std::string& filename);
	void disableStructuredFileSink();
	void setCaptureDisplayEvents(bool enable);
	void setEnabledCategories(const std::vector<std::string>& categories);
	void setBacktrace(bool enable, size_t max_size = 10);

	/// Attach an IDisplay implementation.  Ownership stays with the caller;
	/// the pointer must outlive all emit() calls.
	void setDisplay(IDisplay* d);

	// ── Core emit ─────────────────────────────────────────────────────────────

	std::uint64_t emit(OutputAction action, const OutputContext& context = {});
	std::uint64_t emitDiagnostic(const DiagnosticMessage& diagnostic, bool mirrorToDisplay = true);
	void logStdout(const std::string& message,
	               const std::string& source = {},
	               const std::string& scope  = {});
	void flush();
	void flushSync();

	// ── Spdlog convenience wrappers ───────────────────────────────────────────

	void crit (const std::string& message);
	void err  (const std::string& message);
	void warn (const std::string& message);
	void info (const std::string& message);
	void debug(const std::string& message);
	void trace(const std::string& message);
	void diagnostic(const DiagnosticMessage& diagnostic, bool mirrorToDisplay = true);

	// ── Display session helpers ───────────────────────────────────────────────

	/// Signal start of a top-level command.
	void setPackageTableContext(const PackageTableDisplayContext& context);

	void displaySessionBegin(DisplayMode                    mode,
	                          const std::vector<std::string>& items);

	/// Signal end of a top-level command.
	void displaySessionEnd(bool success, int succeeded, int skipped, int failed);

	/// Hide in-place progress before sudo / PTY prompts write to the terminal.
	void displayProgressSuspend();
	void displayProgressResume();

	// ── Display item helpers ──────────────────────────────────────────────────

	void displayItemBegin  (const std::string& itemId, const std::string& label);
	void displayItemProgress(const std::string& itemId,
	                        const DisplayProgressMetrics& metrics);
	void displayItemStep   (const std::string& itemId, const std::string& step);
	void displayItemSuccess(const std::string& itemId, const std::string& version = {});
	void displayItemSkipped(const std::string& itemId, const std::string& reason = "already installed");
	void displayItemFailure(const std::string& itemId, const std::string& reason);
	void displayItemFailure(const std::string& itemId, const DiagnosticMessage& diagnostic);
	void displayDiagnostic(const DiagnosticMessage& diagnostic,
	                     const std::string& sourceOverride = {},
	                     bool includeSummary = true);

	// ── Display table helpers ─────────────────────────────────────────────────

	void displayTableHeader(const std::vector<std::string>& headers);
	void displayTableRow   (const std::vector<std::string>& cells);
	void displayTableEnd   ();
	void displayUnindentedText(const std::string& text);
};
