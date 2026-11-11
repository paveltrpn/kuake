module;

#include <memory>

module render : handleevent;

import event;
import graph;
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

                if ( _scene ) {
                    // KEY == W.
                    if ( keyEvent->_key == 87 ) {
                        _scene->camera()->setMoveBit( FlyCameraMoveBits::FORWARD );
                    }

                    // KEY == A.
                    if ( keyEvent->_key == 65 ) {
                        _scene->camera()->setMoveBit( FlyCameraMoveBits::LEFT );
                    }

                    // KEY == S.
                    if ( keyEvent->_key == 83 ) {
                        _scene->camera()->setMoveBit( FlyCameraMoveBits::BACKWARD );
                    }

                    // KEY == D.
                    if ( keyEvent->_key == 68 ) {
                        _scene->camera()->setMoveBit( FlyCameraMoveBits::RIGHT );
                    }
                }
                break;
            }
            case tire::KeyAction::RELEASE: {
                if ( _scene ) {
                    // KEY == W.
                    if ( keyEvent->_key == 87 ) {
                        _scene->camera()->unsetMoveBit( FlyCameraMoveBits::FORWARD );
                    }

                    // KEY == A.
                    if ( keyEvent->_key == 65 ) {
                        _scene->camera()->unsetMoveBit( FlyCameraMoveBits::LEFT );
                    }

                    // KEY == S.
                    if ( keyEvent->_key == 83 ) {
                        _scene->camera()->unsetMoveBit( FlyCameraMoveBits::BACKWARD );
                    }

                    // KEY == D.
                    if ( keyEvent->_key == 68 ) {
                        _scene->camera()->unsetMoveBit( FlyCameraMoveBits::RIGHT );
                    }
                }
                break;
            }
        }
    }

    auto mouseOffsetEvent = dynamic_cast<EventMouseOffset*>( event.get() );

    if ( mouseOffsetEvent ) {
        if ( _scene ) {
            _scene->camera()->rotate( mouseOffsetEvent->_offsetX * _mouseSensitivity,
                                      mouseOffsetEvent->_offsetY * _mouseSensitivity );
        }
    }
};

}  // namespace tire
