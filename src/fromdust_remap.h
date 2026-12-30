// Key and button remapping (src/fromdust_remap.cpp).
#pragma once

#include <cstddef>

// From the clock thread: applies the controller remap and runs a capture on the UI thread.
void TickFromdustRemap();
// Puts an action on a button (indices of kControls); an action that was on it gets the old button.
void BindFromdustPad(size_t action, size_t button);
// While the F1 menu is open it reads the controller's own buttons, whatever actions are on them.
void SetFromdustMenuOpen(bool open);
