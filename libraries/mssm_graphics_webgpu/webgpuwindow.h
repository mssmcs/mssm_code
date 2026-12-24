#ifndef WEBGPUWINDOW_H
#define WEBGPUWINDOW_H

#include <memory>
#include <string>

#include "color.h"
#include "glfwindow.h"
#include "webgpu_context.h"
#include "webgpu_surface.h"

// A window that WebGPU draws to. So far it only fills itself with a color:
//
//     WebGpuWindow window("Title", 800, 600);
//     while (window.update(true)) {
//         window.setBackground(mssm::BLUE);
//     }
class WebGpuWindow : public mssm::CoreWindowGLFW
{
private:
    mssm::WebGpuContext                  context;
    std::unique_ptr<mssm::WebGpuSurface> surface;
    WGPUTextureView                      frameView{nullptr}; // owned by surface
    mssm::Color                          background{mssm::BLACK};
public:
    WebGpuWindow(std::string title, int width, int height);

    void setBackground(mssm::Color c) { background = c; }

protected:
    void configure() override;
    bool beginDrawing(bool wasResized) override;
    void endDrawing(bool isClosing) override;
};

#endif // WEBGPUWINDOW_H
