#ifndef NOPEUI_BASE_CURSOR_H_
#define NOPEUI_BASE_CURSOR_H_

namespace nopeui {

// Pointer shape an element asks the host to show. The mapping to a system
// cursor stays in the platform layer, so controls never depend on Win32.
enum class CursorType {
    Arrow,
    SizeHorizontal,
    SizeVertical,
    Text,
    Hand,
};

}  // namespace nopeui

#endif  // NOPEUI_BASE_CURSOR_H_
