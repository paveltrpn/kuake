module;

export module context : presentation;

import : vkinstance;
import : device;

namespace tire {

export struct Presentation final {
    Presentation( const VKInstance *instance,const VKDevice *device );

    Presentation( const Presentation &other ) = delete;
    Presentation( Presentation &&other ) = delete;

    auto operator=( const Presentation &other ) -> Presentation & = delete;
    auto operator=( Presentation &&other ) -> Presentation & = delete;

    ~Presentation();

private:
    const VKInstance *_instance{};
    const VKDevice *_device{};

};

Presentation::Presentation( const VKInstance *instance, const VKDevice *device )
    : _instance{ instance }
    , _device{ device } {
}

Presentation::~Presentation() {
}

}  // namespace tire
