#include "output/live_display.h"

#include "output/terminal/block_progress_bar.h"
#include "output/terminal/progress_phase.h"
#include "output/terminal/tty.h"

#include "plain_display_internal.h"

#include "output/logger.h"

#include <chrono>
#include <iomanip>
#include <sstream>

namespace {

bool has_measurable_progress(const DisplayProgressMetrics& metrics) {
	return metrics.percent.has_value() || metrics.currentBytes.has_value() || metrics.totalBytes.has_value();
}

bool use_live_progress_for(DisplayMode mode) {
	switch (mode) {
		case DisplayMode::LIST:
		case DisplayMode::SEARCH:
		case DisplayMode::OUTDATED:
		case DisplayMode::INFO:
			return false;
		default:
			return true;
	}
}

}  // namespace

LiveDisplay::LiveDisplay() {
	if (reqpack::terminal::use_animated_terminal_ui()) {
		live_ = std::make_unique<reqpack::terminal::LiveProgressController>(
		    out(),
		    [this](const std::string& itemId,
		           const DisplayItemStatus& status,
		           const std::string_view spinnerFrame,
		           const reqpack::terminal::LiveProgressLineStyle& /*style*/) {
			    return format_live_progress_line(itemId, status, spinnerFrame);
		    });
		live_->set_header_formatter([this](const std::string& backend) { return decorateBackendHeader(backend); });
	}
}

std::string LiveDisplay::decorateBackendHeader(const std::string& backend) const {
	return backend;
}

std::string LiveDisplay::decoratePackageName(const std::string& name) const {
	return name;
}

std::size_t LiveDisplay::name_column_width(const std::string& backend) const {
	std::size_t width = 0;
	for (const std::string& itemId : sessionItems_) {
		const auto [itemBackend, name] = plain_display_internal::split_display_item(itemId);
		if (itemBackend == backend) {
			width = std::max(width, plain_display_internal::visual_length(name));
		}
	}
	return width;
}

std::string LiveDisplay::package_row_prefix(const std::string& marker, const std::string& name, const std::string& backend) const {
	std::ostringstream line;
	line << plain_display_internal::kIndent << marker << ' ' << decoratePackageName(plain_display_internal::pad_right_visual(name, name_column_width(backend)));
	return line.str();
}

std::string LiveDisplay::format_elapsed(const std::string& itemId) const {
	const auto it = itemStarted_.find(itemId);
	if (it == itemStarted_.end()) {
		return {};
	}
	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - it->second).count();
	std::ostringstream stream;
	stream << std::fixed << std::setprecision(1) << seconds << 's';
	return stream.str();
}

bool LiveDisplay::use_live_ui() const {
	return live_ != nullptr;
}

bool LiveDisplay::use_animated_session_progress() const {
	return use_live_ui() && use_live_progress_for(sessionMode_);
}

std::string LiveDisplay::decorateSpinnerFrame(const std::string_view frame) const {
	return std::string(frame);
}

std::string LiveDisplay::format_session_banner(const DisplayMode mode, const std::vector<std::string>& items) const {
	return plain_display_internal::action_banner_text(mode, items);
}

std::string LiveDisplay::format_live_progress_line(const std::string& itemId,
                                                   const DisplayItemStatus& status,
                                                   const std::string_view spinnerFrame) const {
	const auto [backend, name] = plain_display_internal::split_display_item(itemId);
	const reqpack::terminal::ProgressPhase phase = reqpack::terminal::classify_progress_step(status.step);
	const bool transfer = phase == reqpack::terminal::ProgressPhase::TRANSFER &&
	                      plain_display_internal::progress_has_byte_transfer(status.metrics);
	if (status.state == DisplayItemState::PENDING) {
		return package_row_prefix(decorateMessage(plain_display_internal::kPendingMark), name, backend) +
		       "  " + decorateMessage("waiting...");
	}

	std::ostringstream line;
	line << package_row_prefix(decorateSpinnerFrame(spinnerFrame), name, backend) << "  ";
	if (transfer) {
		const DisplayProgressMetrics metrics = reqpack::terminal::metrics_for_display_phase(status.metrics, phase);
		const int percent = resolve_progress_percent(metrics).value_or(0);
		line << reqpack::terminal::render_fractional_block_bar(static_cast<double>(percent) / 100.0, PlainDisplay::BAR_WIDTH)
		     << ' ' << decorateStep(reqpack::terminal::format_progress_tail(metrics, phase));
		return line.str();
	}

	std::string label = "installing...";
	if (phase == reqpack::terminal::ProgressPhase::POST_TRANSFER) {
		const std::string step = status.step;
		if (step.find("extract") != std::string::npos || step.find("unpack") != std::string::npos) {
			label = "extracting...";
		}
	} else if (!status.step.empty() && status.step != "starting") {
		label = status.step;
	}
	line << decorateStep(label);
	return line.str();
}

std::string LiveDisplay::format_session_summary(const bool success,
                                                const int succeeded,
                                                const int skipped,
                                                const int failed) const {
	const double elapsed = sessionStarted_.time_since_epoch().count() == 0
	                           ? -1.0
	                           : std::chrono::duration<double>(std::chrono::steady_clock::now() - sessionStarted_).count();
	const std::optional<std::string> summary = plain_display_internal::session_summary_text(
	    sessionMode_, success, succeeded, skipped, failed, static_cast<int>(sessionItems_.size()), elapsed);
	if (!summary.has_value()) {
		return {};
	}
	if (!success || failed > 0) {
		return decorateSummaryFail(*summary);
	}
	return decorateSummaryOk(*summary);
}

std::string LiveDisplay::format_log_branch(const std::string& text, const std::string& source) const {
	const std::string trimmed = plain_display_internal::trim_trailing_newlines(text);
	std::ostringstream line;
	line << plain_display_internal::kIndent;
	switch (plain_display_internal::transcript_line_decoration(trimmed)) {
	case plain_display_internal::TranscriptLineDecoration::Info:
		line << plain_display_internal::kInfoMark << ' ' << decorateMessage(trimmed);
		return line.str();
	case plain_display_internal::TranscriptLineDecoration::Link:
		line << plain_display_internal::kLinkMark << ' ' << decorateMessage(trimmed);
		return line.str();
	case plain_display_internal::TranscriptLineDecoration::None:
		break;
	}
	if (!source.empty()) {
		line << '[' << source << "] ";
	}
	line << decorateMessage(trimmed);
	return line.str();
}

std::string LiveDisplay::format_item_outcome_line(const std::string& /*itemId*/, const std::string& body) const {
	return plain_display_internal::format_item_action_line(plain_display_internal::kSuccessMark, body);
}

std::string LiveDisplay::format_item_step_line(const std::string& itemId, const std::string& step) const {
	std::ostringstream line;
	line << plain_display_internal::kIndent << decorateSpinnerFrame("⠋") << ' ' << itemId;
	if (!step.empty()) {
		line << "  " << decorateStep(step);
	}
	return line.str();
}

void LiveDisplay::onSessionBegin(const DisplayMode mode, const std::vector<std::string>& items) {
	sessionMode_ = mode;
	sessionItems_ = items;
	sessionStarted_ = std::chrono::steady_clock::now();
	itemStarted_.clear();
	lastFailureDetail_.clear();
	shownHints_.clear();
	setSessionContext(mode, items);
	if (use_live_ui() && use_live_progress_for(mode)) {
		const bool transaction = mode == DisplayMode::INSTALL || mode == DisplayMode::REMOVE || mode == DisplayMode::UPDATE ||
		                         mode == DisplayMode::ENSURE;
		live_->begin_session(transaction ? std::string{} : decorateActionBanner(format_session_banner(mode, items)));
		if (transaction) {
			live_->seed_items(items);
		}
		return;
	}
	PlainDisplay::onSessionBegin(mode, items);
}

void LiveDisplay::onSessionEnd(const bool success, const int succeeded, const int skipped, const int failed) {
	if (use_animated_session_progress()) {
		if (failed > 0) {
			const std::string reason = lastFailureDetail_.empty() ? std::string("failed") : lastFailureDetail_;
			for (const std::string& itemId : live_->unresolved_item_ids()) {
				onItemFailure(itemId, reason);
			}
		}
		const std::string summary = format_session_summary(success, succeeded, skipped, failed);
		live_->end_session(success, succeeded, skipped, failed, summary);
		return;
	}
	PlainDisplay::onSessionEnd(success, succeeded, skipped, failed);
}

void LiveDisplay::onItemBegin(const std::string& itemId, const std::string& label) {
	if (use_animated_session_progress()) {
		trackItemBegin(itemId, label);
		itemStarted_[itemId] = std::chrono::steady_clock::now();
		live_->begin_item(itemId, label);
		return;
	}
	PlainDisplay::onItemBegin(itemId, label);
}

void LiveDisplay::onItemProgress(const std::string& itemId, const DisplayProgressMetrics& metrics) {
	if (use_animated_session_progress()) {
		if (Logger::instance().quietTransactionTranscript()
		    && !plain_display_internal::progress_has_byte_transfer(metrics)) {
			return;
		}
		live_->update_item(itemId, metrics, false);
		return;
	}
	PlainDisplay::onItemProgress(itemId, metrics);
}

void LiveDisplay::onItemStep(const std::string& itemId, const std::string& step) {
	if (use_animated_session_progress()) {
		trackItemStep(itemId, step);
		live_->set_step(itemId, step, true);
		return;
	}
	PlainDisplay::onItemStep(itemId, step);
}

void LiveDisplay::onItemSuccess(const std::string& itemId, const std::string& version) {
	if (use_animated_session_progress()) {
		if (!tryMarkItemSuccess(itemId)) {
			return;
		}
		const auto [backend, name] = plain_display_internal::split_display_item(itemId);
		std::ostringstream body;
		body << package_row_prefix(decorateSuccessMarker(plain_display_internal::kSuccessMark), name, backend);
		if (!version.empty()) {
			body << "  " << decorateSuccessVersion(version);
		}
		const std::string elapsed = format_elapsed(itemId);
		if (!elapsed.empty()) {
			body << "  " << decorateSuccessVersion(elapsed);
		}
		body << "  " << decorateSuccessVersion(plain_display_internal::item_outcome_phrase(sessionMode_));
		live_->complete_item(itemId, true, body.str());
		return;
	}
	PlainDisplay::onItemSuccess(itemId, version);
}

void LiveDisplay::onItemSkipped(const std::string& itemId, const std::string& reason) {
	if (use_animated_session_progress()) {
		const auto [backend, name] = plain_display_internal::split_display_item(itemId);
		std::string detail = "skipped";
		if (reason == "already installed") {
			detail = "already installed";
		} else if (reason.find("not installed") != std::string::npos) {
			detail = "not installed";
		} else if (!reason.empty()) {
			detail = reason;
		}
		const std::string line = package_row_prefix(decorateSkippedMarker(plain_display_internal::kSkippedMark), name, backend) +
		                         "  " + decorateSkippedMarker(detail);
		live_->skip_item(itemId, line);
		return;
	}
	PlainDisplay::onItemSkipped(itemId, reason);
}

void LiveDisplay::onItemFailure(const std::string& itemId, const std::string& reason) {
	std::string effectiveReason = reason;
	if (!commitItemFailure(itemId, reason, effectiveReason)) {
		return;
	}
	if (use_animated_session_progress()) {
		const auto [backend, name] = plain_display_internal::split_display_item(itemId);
		std::string detailBody = effectiveReason;
		if (detailBody.rfind("failed: ", 0) == 0) {
			detailBody = detailBody.substr(8);
		}
		if (detailBody.empty() || detailBody == "failed" ||
		    plain_display_internal::is_generic_plugin_failure_summary(detailBody)) {
			detailBody = lastFailureDetail_.empty() ? std::string("command failed") : lastFailureDetail_;
		}
		std::ostringstream line;
		line << package_row_prefix(decorateFailureMarker(plain_display_internal::kErrorMark), name, backend) << "  "
		     << decorateFailureMarker("failed");
		std::istringstream extra(detailBody);
		std::string extraLine;
		int shown = 0;
		while (shown < 3 && std::getline(extra, extraLine)) {
			if (extraLine.empty()) {
				continue;
			}
			line << '\n' << plain_display_internal::kIndent << plain_display_internal::kIndent << "│ "
			     << decorateFailureHint(extraLine);
			++shown;
		}
		if (shown == 0) {
			line << '\n' << plain_display_internal::kIndent << plain_display_internal::kIndent << "│ "
			     << decorateFailureHint("command failed");
		}
		if (const std::optional<std::string> hint =
		        plain_display_internal::failure_hint_for_reason(itemId, effectiveReason);
		    hint.has_value()) {
			if (shownHints_.insert(*hint).second) {
				line << '\n' << plain_display_internal::kIndent << decorateFailureHint("hint: " + hint.value());
			}
		}
		lastFailureDetail_ = detailBody;
		live_->fail_item(itemId, line.str());
		return;
	}
	writeItemFailureLines(itemId, effectiveReason);
}

void LiveDisplay::onMessage(const std::string& text, const std::string& source) {
	if (use_animated_session_progress()) {
		const std::string trimmed = plain_display_internal::trim_trailing_newlines(text);
		const bool failure = trimmed.rfind("failed", 0) == 0 || trimmed.find("error:") != std::string::npos ||
		                     trimmed.find("ERROR:") != std::string::npos;
		if (failure && !trimmed.empty()) {
			std::string detail = trimmed;
			if (detail.rfind("failed: ", 0) == 0) {
				detail = detail.substr(8);
			} else if (detail == "failed") {
				detail = "failed";
			}
			lastFailureDetail_ = detail;
			for (const std::string& itemId : live_->unresolved_item_ids()) {
				onItemFailure(itemId, detail);
			}
		}
		return;
	}
	if (use_live_ui()) {
		live_->log_message(format_log_branch(text, source));
		return;
	}
	PlainDisplay::onMessage(text, source);
}

void LiveDisplay::onUnindentedText(const std::string& text) {
	if (use_live_ui()) {
		live_->prepare_static_output();
	}
	PlainDisplay::onUnindentedText(text);
}

void LiveDisplay::onTableEnd() {
	if (use_live_ui()) {
		live_->prepare_static_output();
	}
	PlainDisplay::onTableEnd();
}

void LiveDisplay::flush() {
	if (use_live_ui()) {
		live_->flush();
		return;
	}
	PlainDisplay::flush();
}

void LiveDisplay::onProgressSuspend() {
	if (use_live_ui()) {
		live_->suspend_for_external_output();
	}
}

void LiveDisplay::onProgressResume() {
	if (use_live_ui()) {
		live_->resume_after_external_output();
	}
}
