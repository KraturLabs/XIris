#pragma once

namespace xi12::native::shutdown_diagnostics {
// Opt-in only. The handler remains resident until process termination so it can
// observe failures after the D3D device's final Release.
bool start(const wchar_t *directory);
void checkpoint(const char *stage);
}
