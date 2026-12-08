#pragma once

namespace reqpack::terminal {

/// True when stdout is an interactive terminal (not a pipe or file).
bool is_stdout_tty();

/// False when NO_COLOR is set. Independent of whether the live row animates.
bool colors_enabled();

/// True when in-place rows should run (stdout is a TTY).
bool use_animated_terminal_ui();

}  // namespace reqpack::terminal
