#include "output/terminal/tty.h"

#include <cstdlib>
#include <unistd.h>

namespace reqpack::terminal {

bool is_stdout_tty() {
	return isatty(STDOUT_FILENO) != 0;
}

bool colors_enabled() {
	const char* noColor = std::getenv("NO_COLOR");
	return noColor == nullptr || noColor[0] == '\0';
}

bool use_animated_terminal_ui() {
	return is_stdout_tty();
}

}  // namespace reqpack::terminal
