#include "mutedevents.h"

namespace mssm {

void MutedEvents::update()
{
    allowed.clear();
    for (const Event& event : eventSource->events()) {
        if (event.evtType == EvtType::KeyRelease || event.evtType == EvtType::MusicEvent || event.evtType == EvtType::WindowResize) {
            allowed.push_back(event);
        }
    }
}

} // namespace mssm
