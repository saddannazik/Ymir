#pragma once

#include <app/ui/window_base.hpp>

namespace app::ui {

class AboutWindow : public WindowBase {
public:
    AboutWindow(SharedContext &context);

protected:
    void PrepareWindow() override;
    void DrawContents() override;

private:
    void DrawAboutTab();

    // Visionmir: height each row of cards needs (measured on the previous frame), so no card cuts its text
    float m_cardRowHeight[2] = {0.0f, 0.0f};
    void DrawDependenciesTab();
    void DrawAcknowledgementsTab();
};

} // namespace app::ui
