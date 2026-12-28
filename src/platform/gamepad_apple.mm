// F59: gamepads on macOS through the GameController framework. Controllers arrive while Window::pollEvents() runs.
#include "gamepad_detail.hpp"

#import <Foundation/Foundation.h>
#import <GameController/GameController.h>

namespace fuhgl {

struct Gamepads::Impl {
    NSMapTable<GCController*, NSNumber*>* ids = [NSMapTable weakToStrongObjectsMapTable];
    int nextId = 1;
};

Gamepads::Gamepads() : impl_(std::make_unique<Impl>()) {}
Gamepads::~Gamepads() = default;

const std::vector<PadState>& Gamepads::poll() {
    pads_.clear();
    @autoreleasepool {
        for (GCController* controller in [GCController controllers]) {
            GCExtendedGamepad* from = controller.extendedGamepad;
            if (!from) continue; // a remote control
            NSNumber* known = [impl_->ids objectForKey:controller];
            if (!known) {
                known = @(impl_->nextId++);
                [impl_->ids setObject:known forKey:controller];
            }
            PadState pad;
            pad.id = known.intValue;
            if (const char* name = controller.vendorName.UTF8String) pad.name = name;
            using detail::set;
            set(pad, PadButton::A, from.buttonA.pressed);
            set(pad, PadButton::B, from.buttonB.pressed);
            set(pad, PadButton::X, from.buttonX.pressed);
            set(pad, PadButton::Y, from.buttonY.pressed);
            set(pad, PadButton::LeftBumper, from.leftShoulder.pressed);
            set(pad, PadButton::RightBumper, from.rightShoulder.pressed);
            set(pad, PadButton::Up, from.dpad.up.pressed);
            set(pad, PadButton::Down, from.dpad.down.pressed);
            set(pad, PadButton::Left, from.dpad.left.pressed);
            set(pad, PadButton::Right, from.dpad.right.pressed);
            if (@available(macOS 10.14.1, *)) {
                set(pad, PadButton::LeftStick, from.leftThumbstickButton.pressed);
                set(pad, PadButton::RightStick, from.rightThumbstickButton.pressed);
            }
            if (@available(macOS 10.15, *)) {
                set(pad, PadButton::Start, from.buttonMenu.pressed);
                set(pad, PadButton::Back, from.buttonOptions.pressed);
            }
            pad.leftX = from.leftThumbstick.xAxis.value;
            pad.leftY = from.leftThumbstick.yAxis.value;
            pad.rightX = from.rightThumbstick.xAxis.value;
            pad.rightY = from.rightThumbstick.yAxis.value;
            pad.leftTrigger = from.leftTrigger.value;
            pad.rightTrigger = from.rightTrigger.value;
            pads_.push_back(std::move(pad));
        }
    }
    return pads_;
}

} // namespace fuhgl
