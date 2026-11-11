module;

#include <memory>

module render : handleevent;

import event;
import : rendervk;

namespace tire {

auto RenderVK::handleEvent( std::shared_ptr<EventBase> event ) -> void {
    auto windowEvent = dynamic_cast<EventWindow*>( event.get() );

    if ( windowEvent ) {
        switch ( windowEvent->_action ) {
            case tire::WindowEventEnum::SHOULD_CLOSE: {
                _run = false;
                return;
            }
            case tire::WindowEventEnum::RESIZED: {
                _pendingWidth = static_cast<uint32_t>( windowEvent->_width );
                _pendingHeight = static_cast<uint32_t>( windowEvent->_height );
                _resizePending = true;
                return;
            }
        }
    }

    auto keyEvent = dynamic_cast<EventKey*>( event.get() );

    if ( keyEvent ) {
        switch ( keyEvent->_action ) {
            case tire::KeyAction::PRESS: {
                if ( keyEvent->_key == 71 ) {
                    _holdMouse = !_holdMouse;
                    return;
                }

                // KEY == Escape.
                if ( keyEvent->_key == 256 ) {
                    _run = false;
                    return;
                }
                break;
            }
            case tire::KeyAction::RELEASE: {
                break;
            }
        }
    }
};

}  // namespace tire
