#pragma once

#include <app/shared_context.hpp>

namespace app::ui::widgets {

// Visionmir: showConfigureButton = false hides the button that opens the separate configuration window
bool PeripheralSelector(SharedContext &ctx, uint32 portIndex, bool showConfigureButton = true);

bool Port1PeripheralSelector(SharedContext &ctx);
bool Port2PeripheralSelector(SharedContext &ctx);

} // namespace app::ui::widgets
