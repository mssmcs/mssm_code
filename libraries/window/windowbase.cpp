#include "windowbase.h"
#include <algorithm>
#include <cstdlib>
#include <limits>
#include <string_view>

using namespace std;

using namespace mssm;

static constexpr std::chrono::microseconds MaxElapsed{100000};

CoreWindow::CoreWindow(string title, int width, int height)
    : title{title}
{
    currentWidth = width;
    currentHeight = height;

    if (const char* frames = std::getenv("MSSM_CLOSE_AFTER_FRAMES")) {
        setCloseAfterFrames(std::atoi(frames));
    }
    if (const char* vsync = std::getenv("MSSM_VSYNC")) {
        forcedVsync = std::string_view(vsync) != "0";
    }
}

CoreWindow::~CoreWindow()
{
}


void CoreWindow::setGotResize(int width, int height)
{
    gotResizeEvent = true;
    currentWidth = width;
    currentHeight = height;
}

bool CoreWindow::update(bool autoEndDrawing)
{
    if (!configured) {
        configure();
        lateConfigure();
        start_time =
            std::chrono::duration_cast<std::chrono::microseconds>
            (std::chrono::steady_clock::now().time_since_epoch()).count();
        lastDrawTime = std::chrono::steady_clock::now();
    }
    else if (isDrawing && !closed && autoEndDrawing) {
        // submit previous drawing commands
        framesDrawn++;
        bool enoughFrames = closeAfterFrames > 0 && framesDrawn >= closeAfterFrames;
        endDrawing(enoughFrames || shouldClose());
        isDrawing = false;
        if (enoughFrames) {
            close();
        }
    }

    if (closed || shouldClose()) {
        close();
        return false;
    }

    if (graphicsSettings.fullScreen != isFullScreen) {
        isFullScreen = graphicsSettings.fullScreen;
        handleToggleFullScreen();
    }

    if (bool vsync = forcedVsync.value_or(graphicsSettings.vsync); vsync != hasVsync) {
        hasVsync = vsync;
        handleVsync(vsync);
    }

    if (bool capture = requestCapturedMouse && !inputIsMuted; capture != isMouseCaptured()) {
        handleCaptureMouse(capture);
        setMouseCaptured(capture);
    }

    updateInputs();

    pollEvents();

    bool wasResized = gotResizeEvent;

    if (gotResizeEvent) {
        gotResizeEvent = false;
        postEvent(currentWidth, currentHeight, EvtType::WindowResize, ModKey::None, 0);
    }

    isDrawing = beginDrawing(wasResized);

    auto currDrawTime = std::chrono::steady_clock::now();
    elapsed = std::min(std::chrono::duration_cast<std::chrono::microseconds>(currDrawTime - lastDrawTime),
                       MaxElapsed).count();
    lastDrawTime = currDrawTime;

    pollEventsAfterWait();

    return true;
}

void CoreWindow::toggleFullScreen()
{
    graphicsSettings.fullScreen = !graphicsSettings.fullScreen;
}

//#include <utility>

// TODO: think about this.  if valuable, move to utility
template <typename T>
typename std::vector<T>::iterator append(std::vector<T>&& src, std::vector<T>& dest)
{
    typename std::vector<T>::iterator result;

    if (dest.empty()) {

        dest = std::move(src);
        result = std::begin(dest);
    } else {
        result = dest.insert(std::end(dest),
                             std::make_move_iterator(std::begin(src)),
                             std::make_move_iterator(std::end(src)));
    }

    src.clear();
    src.shrink_to_fit();

    return result;
}

const std::vector<Event>& EventManager::events() const
{
    return _events;
}

void CoreWindow::configure()
{
    configured = true;


}

void CoreWindow::lateConfigure()
{

}



