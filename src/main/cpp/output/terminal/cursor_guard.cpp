#include "output/terminal/cursor_guard.h"

#include <csignal>
#include <unistd.h>

namespace reqpack::terminal {

namespace {

struct sigaction previousInterrupt {};
struct sigaction previousTerminate {};
int guardDepth = 0;

void restore_cursor_and_reraise(int signalNumber) {
	const char showCursor[] = "\x1b[?25h";
	const ssize_t written = ::write(STDOUT_FILENO, showCursor, sizeof(showCursor) - 1);
	(void)written;
	struct sigaction* previous = signalNumber == SIGINT ? &previousInterrupt : &previousTerminate;
	sigaction(signalNumber, previous, nullptr);
	raise(signalNumber);
}

void install_cursor_signals() {
	if (guardDepth++ > 0) {
		return;
	}
	struct sigaction action {};
	action.sa_handler = restore_cursor_and_reraise;
	sigemptyset(&action.sa_mask);
	action.sa_flags = 0;
	sigaction(SIGINT, &action, &previousInterrupt);
	sigaction(SIGTERM, &action, &previousTerminate);
}

void remove_cursor_signals() {
	if (guardDepth == 0 || --guardDepth > 0) {
		return;
	}
	sigaction(SIGINT, &previousInterrupt, nullptr);
	sigaction(SIGTERM, &previousTerminate, nullptr);
}

}  // namespace

CursorGuard::CursorGuard() {
	if (use_animated_terminal_ui()) {
		indicators::show_console_cursor(false);
		install_cursor_signals();
		active_ = true;
	}
}

CursorGuard::~CursorGuard() {
	if (active_) {
		indicators::show_console_cursor(true);
		remove_cursor_signals();
	}
}

}  // namespace reqpack::terminal
