#pragma once
#include <cstddef>

namespace xi12::look {
// The look helper's role: serves the renderer's hand-offs until it is asked to stop or its owner ends. The mapping's
// magic has been checked; the version and size are checked here. `nvidia_folder`: where NVIDIA's DLLs are
// (nvngx_dlss.dll; null: beside the helper). Returns the process exit code.
int look_role(const wchar_t *mapping, void *view, size_t size, const wchar_t *nvidia_folder);
}
