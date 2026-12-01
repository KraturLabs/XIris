#pragma once
#include "../rtworker/protocol.hpp"
#include <windows.h>

namespace xi12::native {
// The ring of shapes and placements the look helper reads (the sun). The look link makes and serves it
// (LookLink::scene, its helper `worker`): nothing is launched, watched or closed here. A new link or helper is a new
// host() call (RtAssets then sends every asset again).
class RtService {
  public:
    void host(rt::Control *control, DWORD worker) { control_ = control; pid_ = control ? worker : 0; }
    DWORD pid() const { return pid_; }
    bool ready() const { return control_ != nullptr; }
    rt::Control *control() const { return control_; }

  private:
    rt::Control *control_ = nullptr;
    DWORD pid_ = 0;
};
} // namespace xi12::native
